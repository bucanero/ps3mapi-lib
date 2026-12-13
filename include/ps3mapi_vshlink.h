/*
 * vshlink, program side: load a VSH plugin of your own and have it do things
 * only the XMB can (notifications, download queue, package install, ...).
 * Needs Cobra/Mamba/HEN (PS3MAPI).  See docs/VSHLINK.md.
 *
 *   vshlink_plugin_t plugin;
 *   vshlink_t conn;
 *   vshlink_reply_t reply;
 *
 *   if (vshlink_plugin_load("/dev_hdd0/game/MYAPP0001/USRDIR/myplugin.sprx", &plugin) == 0 &&
 *       vshlink_open(&conn, MY_KEY, MY_REPLY_KEY, 5000) == 0) {
 *       vshlink_notify(&conn, "Hello from my app");
 *       vshlink_call_data(&conn, MY_OP_INSTALL, path, strlen(path) + 1, &reply, 10000);
 *       vshlink_close(&conn);
 *   }
 *   vshlink_plugin_unload(&plugin);
 *
 * MIT License, Copyright (c) 2026 Damián Parrino
 */
#ifndef __PS3MAPI_VSHLINK_H__
#define __PS3MAPI_VSHLINK_H__

#include <stdint.h>
#include <sys/event_queue.h>
#include "vshlink_proto.h"

/* A plugin in a VSH slot. */
typedef struct {
	int slot;                   /* 1-6, or 0 */
	int loaded;                 /* 1 when vshlink_plugin_load loaded it (unload will unload it) */
} vshlink_plugin_t;

/* A connection to a plugin; caller-allocated, fields private. */
typedef struct {
	uint64_t          key, reply_key;
	sys_event_queue_t replies;
	sys_event_port_t  port;
	uint32_t          seq;
	uint32_t          plugin_version;
	int               open;
} vshlink_t;

/* Find the plugin in a VSH slot by its file path, or load it into a free
   slot.  Returns 0 or VSHLINK_E_NO_PS3MAPI / _NO_SLOT / _LOAD. */
int vshlink_plugin_load(const char *sprx_path, vshlink_plugin_t *plugin);

/* Unload the plugin if vshlink_plugin_load loaded it; else leave it. */
int vshlink_plugin_unload(vshlink_plugin_t *plugin);

/* Connect to the plugin's command queue (retrying for timeout_ms while it
   starts) and say hello.  Returns 0 or an error. */
int vshlink_open(vshlink_t *link, uint64_t key, uint64_t reply_key, uint32_t timeout_ms);

/* The plugin's version, from its hello reply. */
static inline uint32_t vshlink_plugin_version(const vshlink_t *link) { return link->plugin_version; }

/* Send a command and wait for its reply.  Returns 0 (then see reply->result)
   or an error (VSHLINK_E_TIMEOUT, lv2 errors). */
int vshlink_call(vshlink_t *link, uint8_t op, uint32_t arg, uint64_t data_2, uint64_t data_3,
		 vshlink_reply_t *reply, uint32_t timeout_ms);

/* Send a command without waiting for a reply. */
int vshlink_send(vshlink_t *link, uint8_t op, uint32_t arg, uint64_t data_2, uint64_t data_3);

/* Send len bytes into the plugin's buffer (DATA events), then the command
   with arg = len, and wait for its reply. */
int vshlink_call_data(vshlink_t *link, uint8_t op, const void *data, uint32_t len,
		      vshlink_reply_t *reply, uint32_t timeout_ms);

/* Show an XMB notification (the plugin must allow NOTIFY).  Returns 0 or an
   error.  It shows over a program only while the program draws frames. */
int vshlink_notify(vshlink_t *link, const char *text);

/* Say goodbye and free the queue and port. */
void vshlink_close(vshlink_t *link);

#endif /* __PS3MAPI_VSHLINK_H__ */
