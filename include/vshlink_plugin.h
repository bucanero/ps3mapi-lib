/*
 * vshlink, plugin side: the command loop of a VSH plugin that serves a
 * program (see ps3mapi_vshlink.h and docs/VSHLINK.md).  Uses only lv2 calls
 * and memcpy/memset, so it links into a -nostdlib plugin (libvsh's stdc).
 *
 *   static uint8_t buffer[1024];
 *   static vshlink_server_t server;
 *
 *   static int handle(vshlink_server_t *s, const vshlink_cmd_t *cmd, vshlink_reply_t *reply)
 *   {
 *       switch (cmd->op) {
 *       case MY_OP_INSTALL:              // the path came as DATA: cmd->data, cmd->len
 *           reply->result = install(cmd->data);
 *           return 1;                    // send the reply
 *       }
 *       return VSHLINK_UNHANDLED;
 *   }
 *
 *   static void run(vsh_plugin_thread *t)
 *   {
 *       if (vshlink_server_open(&server, MY_KEY, 1, buffer, sizeof(buffer), handle, NULL) != 0)
 *           return;
 *       server.notify = vshlink_notify_vshtask;   // allow NOTIFY
 *       while (!vshPluginShouldStop(t))
 *           vshlink_server_poll(&server, 200 * 1000);
 *       vshlink_server_close(&server);
 *   }
 *
 * MIT License, Copyright (c) 2026 Damián Parrino
 */
#ifndef __VSHLINK_PLUGIN_H__
#define __VSHLINK_PLUGIN_H__

#include <stdint.h>
#include <sys/event_queue.h>
#include "vshlink_proto.h"

#define VSHLINK_UNHANDLED (-1)

typedef struct {
	uint8_t     op;
	uint32_t    seq;
	uint32_t    arg;            /* for data commands: the data length */
	uint64_t    data_2, data_3;
	const char *data;           /* the plugin's buffer, 0-terminated after len bytes */
	uint32_t    len;            /* data sent with the command: min(arg, buffer size - 1); 0 if none */
	int         truncated;      /* the data was longer than the buffer */
} vshlink_cmd_t;

typedef struct vshlink_server vshlink_server_t;

/* Return 1 to send *reply, 0 to send none, VSHLINK_UNHANDLED to answer
   VSHLINK_E_UNSUPPORTED. */
typedef int (*vshlink_handler_t)(vshlink_server_t *s, const vshlink_cmd_t *cmd, vshlink_reply_t *reply);

/* Shows text as an XMB notification; returns its result.  Set
   server.notify to allow NOTIFY (vshlink_notify_vshtask uses libvsh's
   vshtask_notify). */
typedef int32_t (*vshlink_notify_t)(const char *text);
int32_t vshlink_notify_vshtask(const char *text);

struct vshlink_server {
	uint64_t          key;
	uint32_t          version;
	sys_event_queue_t queue;
	sys_event_port_t  reply_port;
	int               connected;
	char             *buffer;
	uint32_t          size;
	vshlink_handler_t handler;
	vshlink_notify_t  notify;   /* NULL: NOTIFY answers VSHLINK_E_UNSUPPORTED */
	void             *user;
	/* private */
	uint64_t          client;   /* event source of the accepted HELLO's port */
	int               has_data; /* DATA for the command with sequence data_seq */
	uint32_t          data_seq;
};

/* Create the command queue (key) and set up; buffer receives DATA.
   Returns 0 or an lv2 error (EEXIST: another plugin uses the key). */
int vshlink_server_open(vshlink_server_t *s, uint64_t key, uint32_t version, void *buffer, uint32_t size,
			vshlink_handler_t handler, void *user);

/* Wait up to timeout_us for one command and handle it.  Returns 0, or
   ETIMEDOUT when none came (call it again), or another lv2 error. */
int vshlink_server_poll(vshlink_server_t *s, uint32_t timeout_us);

/* Send an extra reply (for a handler that answers later). */
int vshlink_server_reply(vshlink_server_t *s, uint8_t op, uint32_t seq, const vshlink_reply_t *reply);

/* Drop the connection and destroy the queue. */
void vshlink_server_close(vshlink_server_t *s);

#endif /* __VSHLINK_PLUGIN_H__ */
