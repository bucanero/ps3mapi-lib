/*
 * vshlink, plugin side (vshlink_plugin.h): the command loop a VSH plugin runs
 * in its thread.  Only lv2 calls and memcpy/memset, so it links into a
 * -nostdlib plugin.  See docs/VSHLINK.md.
 *
 * MIT License, Copyright (c) 2026 Damián Parrino
 */
#include <string.h>
#include <ppu-lv2.h>
#include <sys/event_queue.h>
#include "vshlink_plugin.h"

#ifndef SYS_EVENT_PORT_IPC
#define SYS_EVENT_PORT_IPC 0x03
static s32 sysEventPortConnectIpc(sys_event_port_t port, sys_ipc_key_t key)
{
	lv2syscall2(140, port, key);
	return_to_user_prog(s32);
}
#endif

static void drop_connection(vshlink_server_t *s)
{
	if (!s->connected)
		return;
	sysEventPortDisconnect(s->reply_port);
	sysEventPortDestroy(s->reply_port);
	s->connected = 0;
	s->has_data = 0;
}

int vshlink_server_reply(vshlink_server_t *s, uint8_t op, uint32_t seq, const vshlink_reply_t *reply)
{
	s32 res;

	if (!s->connected)
		return VSHLINK_E_CONNECT;
	res = sysEventPortSend(s->reply_port, VSHLINK_DATA1(op, seq, (uint32_t)reply->result), reply->value,
			       reply->value2);
	if (res != 0)
		drop_connection(s);     /* the program is gone: wait for a new hello */
	return res;
}

static void hello(vshlink_server_t *s, const sys_event_t *ev, uint32_t seq)
{
	vshlink_reply_t reply = { 0, s->version, 0 };

	drop_connection(s);             /* one program at a time: the last one wins */
	if (sysEventPortCreate(&s->reply_port, SYS_EVENT_PORT_IPC, SYS_EVENT_PORT_NO_NAME) != 0)
		return;
	if (sysEventPortConnectIpc(s->reply_port, ev->data_2) != 0) {
		sysEventPortDestroy(s->reply_port);
		return;
	}
	s->connected = 1;
	s->client = ev->source;         /* events from other ports are now ignored */
	if (VSHLINK_ARG(ev->data_1) != VSHLINK_PROTOCOL)
		reply.result = VSHLINK_E_VERSION;
	vshlink_server_reply(s, VSHLINK_OP_HELLO, seq, &reply);
}

static void handle(vshlink_server_t *s, const sys_event_t *ev)
{
	vshlink_cmd_t cmd;
	vshlink_reply_t reply = { 0, 0, 0 };
	int send;

	cmd.op = VSHLINK_OP(ev->data_1);
	cmd.seq = VSHLINK_SEQ(ev->data_1);
	cmd.arg = VSHLINK_ARG(ev->data_1);
	cmd.data_2 = ev->data_2;
	cmd.data_3 = ev->data_3;

	if (cmd.op == VSHLINK_OP_HELLO) {
		hello(s, ev, cmd.seq);
		return;
	}

	/* Only the connected program is served.  A program that another one
	   replaced can still send (its BYE, say), but must not touch the new
	   connection.  A port without a name has a source unique to it
	   (process id << 32 | port id). */
	if (!s->connected || ev->source != s->client)
		return;

	switch (cmd.op) {
	case VSHLINK_OP_DATA:
		/* DATA carries the sequence of the command it belongs to; a new
		   sequence starts a new payload and drops one never completed. */
		if (!s->has_data || s->data_seq != cmd.seq) {
			s->has_data = 1;
			s->data_seq = cmd.seq;
		}
		if (s->size && cmd.arg < s->size - 1) {
			const uint64_t words[2] = { ev->data_2, ev->data_3 };
			uint32_t room = s->size - 1 - cmd.arg;

			memcpy(s->buffer + cmd.arg, words, room < 16 ? room : 16);
		}
		return;

	case VSHLINK_OP_BYE:
		drop_connection(s);
		return;
	}

	/* A command; with data when DATA with its sequence came first (arg is
	   then its length). */
	cmd.len = 0;
	cmd.truncated = 0;
	if (s->has_data && s->data_seq == cmd.seq && s->size) {
		cmd.len = cmd.arg < s->size ? cmd.arg : s->size - 1;
		cmd.truncated = cmd.arg > s->size - 1;
	}
	if (s->size)
		s->buffer[cmd.len] = 0;
	cmd.data = s->buffer;
	s->has_data = 0;

	if (cmd.op == VSHLINK_OP_NOTIFY) {
		reply.result = s->notify ? s->notify(cmd.data) : VSHLINK_E_UNSUPPORTED;
		send = 1;
	} else {
		send = s->handler ? s->handler(s, &cmd, &reply) : VSHLINK_UNHANDLED;
	}
	if (send == VSHLINK_UNHANDLED) {
		reply.result = VSHLINK_E_UNSUPPORTED;
		send = 1;
	}
	if (send)
		vshlink_server_reply(s, cmd.op, cmd.seq, &reply);
}

int vshlink_server_open(vshlink_server_t *s, uint64_t key, uint32_t version, void *buffer, uint32_t size,
			vshlink_handler_t handler, void *user)
{
	sys_event_queue_attr_t attr = { SYS_EVENT_QUEUE_FIFO, SYS_EVENT_QUEUE_PPU, "vshlnks" };

	memset(s, 0, sizeof(*s));
	s->key = key;
	s->version = version;
	s->buffer = buffer;
	s->size = size;
	s->handler = handler;
	s->user = user;
	if (size)
		s->buffer[0] = 0;
	return sysEventQueueCreate(&s->queue, &attr, key, 64);
}

int vshlink_server_poll(vshlink_server_t *s, uint32_t timeout_us)
{
	sys_event_t ev;
	s32 res = sysEventQueueReceive(s->queue, &ev, timeout_us);

	if (res == 0)
		handle(s, &ev);
	return res;
}

void vshlink_server_close(vshlink_server_t *s)
{
	drop_connection(s);
	sysEventQueueDestroy(s->queue, SYS_EVENT_QUEUE_FORCE_DESTROY);
}
