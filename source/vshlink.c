/*
 * vshlink, program side (ps3mapi_vshlink.h).  See docs/VSHLINK.md.
 *
 * MIT License, Copyright (c) 2026 Damián Parrino
 */
#include <string.h>
#include <ppu-lv2.h>
#include <sys/event_queue.h>
#include <sys/systime.h>
#include "ps3mapi_ps3_lib.h"
#include "ps3mapi_vshlink.h"

/* PSL1GHT before PRX support has no IPC event ports. */
#ifndef SYS_EVENT_PORT_IPC
#define SYS_EVENT_PORT_IPC 0x03
static s32 sysEventPortConnectIpc(sys_event_port_t port, sys_ipc_key_t key)
{
	lv2syscall2(140, port, key);
	return_to_user_prog(s32);
}
#endif

#define POLL_US 100000
#define LV2_ETIMEDOUT ((s32)0x8001000B)

/* Microseconds left until deadline (sysGetSystemTime() time), 0 when past. */
static uint32_t remaining_us(s64 deadline)
{
	s64 left = deadline - sysGetSystemTime();

	return left > 0 ? (uint32_t)left : 0;
}

/* ------------------------------------------------------------------------- */
/* Loading */

int vshlink_plugin_load(const char *sprx_path, vshlink_plugin_t *plugin)
{
	int slot;

	plugin->slot = 0;
	plugin->loaded = 0;
	if (!has_ps3mapi())
		return VSHLINK_E_NO_PS3MAPI;

	slot = ps3mapi_get_vsh_plugin_slot_by_filename(sprx_path);
	if (slot > 0) {
		plugin->slot = slot;            /* already there: leave it on unload */
		return 0;
	}
	slot = ps3mapi_get_vsh_plugin_free_slot();
	if (slot <= 0)
		return VSHLINK_E_NO_SLOT;
	if (cobra_mamba_load_prx_module(slot, (char *)sprx_path, NULL, 0) != 0)
		return VSHLINK_E_LOAD;
	plugin->slot = slot;
	plugin->loaded = 1;
	return 0;
}

int vshlink_plugin_unload(vshlink_plugin_t *plugin)
{
	int res = 0;

	if (plugin->loaded && plugin->slot > 0) {
		res = cobra_mamba_unload_prx_module(plugin->slot);
		if (res != 0)
			return res;             /* still loaded: keep the handle to retry */
	}
	plugin->slot = 0;
	plugin->loaded = 0;
	return 0;
}

/* ------------------------------------------------------------------------- */
/* Connection */

int vshlink_send(vshlink_t *link, uint8_t op, uint32_t arg, uint64_t data_2, uint64_t data_3)
{
	if (!link->open)
		return VSHLINK_E_CONNECT;
	return sysEventPortSend(link->port, VSHLINK_DATA1(op, link->seq, arg), data_2, data_3);
}

/* Wait for the reply to (op, current sequence); other events are dropped. */
static int wait_reply(vshlink_t *link, uint8_t op, vshlink_reply_t *reply, uint32_t timeout_ms)
{
	s64 deadline = sysGetSystemTime() + (s64)timeout_ms * 1000;
	sys_event_t ev;
	uint32_t left;
	s32 res;

	/* A receive timeout of 0 would wait forever: stop when none is left. */
	while ((left = remaining_us(deadline)) > 0) {
		res = sysEventQueueReceive(link->replies, &ev, left);
		if (res == LV2_ETIMEDOUT)
			break;
		if (res != 0)
			return res;
		if (VSHLINK_OP(ev.data_1) != op || VSHLINK_SEQ(ev.data_1) != (link->seq & 0xffffff))
			continue;
		reply->result = (int32_t)VSHLINK_ARG(ev.data_1);
		reply->value = ev.data_2;
		reply->value2 = ev.data_3;
		return 0;
	}
	return VSHLINK_E_TIMEOUT;
}

int vshlink_open(vshlink_t *link, uint64_t key, uint64_t reply_key, uint32_t timeout_ms)
{
	sys_event_queue_attr_t attr = { SYS_EVENT_QUEUE_FIFO, SYS_EVENT_QUEUE_PPU, "vshlink" };
	vshlink_reply_t reply;
	s64 deadline;
	uint32_t left;
	s32 res;

	memset(link, 0, sizeof(*link));
	link->key = key;
	link->reply_key = reply_key;

	res = sysEventQueueCreate(&link->replies, &attr, reply_key, 32);
	if (res != 0)
		return res;
	res = sysEventPortCreate(&link->port, SYS_EVENT_PORT_IPC, SYS_EVENT_PORT_NO_NAME);
	if (res != 0)
		goto fail_queue;

	/* The plugin creates its queue when its thread starts: retry. */
	deadline = sysGetSystemTime() + (s64)timeout_ms * 1000;
	for (;;) {
		res = sysEventPortConnectIpc(link->port, key);
		left = remaining_us(deadline);
		if (res == 0 || left == 0)
			break;
		sysUsleep(left < POLL_US ? left : POLL_US);
	}
	if (res != 0) {
		res = VSHLINK_E_CONNECT;
		goto fail_port;
	}
	link->open = 1;

	link->seq++;
	res = vshlink_send(link, VSHLINK_OP_HELLO, VSHLINK_PROTOCOL, reply_key, 0);
	if (res == 0)
		res = wait_reply(link, VSHLINK_OP_HELLO, &reply, 2000);
	if (res == 0 && reply.result != 0)
		res = reply.result;             /* VSHLINK_E_VERSION */
	if (res != 0) {
		vshlink_close(link);
		return res;
	}
	link->plugin_version = (uint32_t)reply.value;
	return 0;

fail_port:
	sysEventPortDestroy(link->port);
fail_queue:
	sysEventQueueDestroy(link->replies, SYS_EVENT_QUEUE_FORCE_DESTROY);
	return res;
}

int vshlink_call(vshlink_t *link, uint8_t op, uint32_t arg, uint64_t data_2, uint64_t data_3,
		 vshlink_reply_t *reply, uint32_t timeout_ms)
{
	int res;

	link->seq++;
	res = vshlink_send(link, op, arg, data_2, data_3);
	return res != 0 ? res : wait_reply(link, op, reply, timeout_ms);
}

static int send_data(vshlink_t *link, const void *data, uint32_t len)
{
	const uint8_t *bytes = data;
	uint32_t off;
	int res = 0;

	for (off = 0; off < len && res == 0; off += 16) {
		uint64_t words[2] = { 0, 0 };

		memcpy(words, bytes + off, len - off < 16 ? len - off : 16);
		res = vshlink_send(link, VSHLINK_OP_DATA, off, words[0], words[1]);
	}
	return res;
}

int vshlink_call_data(vshlink_t *link, uint8_t op, const void *data, uint32_t len,
		      vshlink_reply_t *reply, uint32_t timeout_ms)
{
	int res;

	link->seq++;
	res = send_data(link, data, len);
	if (res == 0)
		res = vshlink_send(link, op, len, 0, 0);
	return res != 0 ? res : wait_reply(link, op, reply, timeout_ms);
}

int vshlink_notify(vshlink_t *link, const char *text)
{
	vshlink_reply_t reply;
	int res = vshlink_call_data(link, VSHLINK_OP_NOTIFY, text, strlen(text), &reply, 2000);

	return res != 0 ? res : reply.result;
}

void vshlink_close(vshlink_t *link)
{
	if (!link->open)
		return;
	link->seq++;
	vshlink_send(link, VSHLINK_OP_BYE, 0, 0, 0);
	sysEventPortDisconnect(link->port);
	sysEventPortDestroy(link->port);
	sysEventQueueDestroy(link->replies, SYS_EVENT_QUEUE_FORCE_DESTROY);
	link->open = 0;
}
