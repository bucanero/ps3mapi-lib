/*
 * The vshcompanion example's VSH plugin: it runs inside the XMB and does what
 * the program, in the game process, cannot do itself (show XMB
 * notifications), on the program's request.  vshlink's server
 * (vshlink_plugin.h) takes the commands; this file only answers them.
 *
 * Every step is logged to /dev_hdd0/game/VSHCMP001/USRDIR/companion.log (the
 * program's folder) and to /dev_usb000/companion.log when a USB drive is in.
 */
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/moduleexport.h>
#include <vsh/vsh.h>
#include <vsh/plugin.h>
#include "vshlink_plugin.h"
#include "companion.h"

SYS_MODULE_INFO(vshcompanion, 0, 2, 0);
SYS_MODULE_START(plugin_start);
SYS_MODULE_STOP(plugin_stop);

static const char *log_paths[] = { "/dev_hdd0/game/VSHCMP001/USRDIR/companion.log",
				    "/dev_usb000/companion.log" };

static vsh_plugin_thread worker;
static vshlink_server_t server;
static char buffer[COMPANION_TEXT_MAX];

static void log_line(const char *line)
{
	unsigned i;
	u64 written;

	for (i = 0; i < sizeof(log_paths) / sizeof(log_paths[0]); i++) {
		s32 fd;

		if (sysLv2FsOpen(log_paths[i], SYS_O_WRONLY | SYS_O_CREAT | SYS_O_APPEND, &fd, 0666, NULL, 0) != 0)
			continue;
		sysLv2FsWrite(fd, line, strlen(line), &written);
		sysLv2FsFsync(fd);
		sysLv2FsClose(fd);
	}
}

#define LOG(...) do { char l_[COMPANION_TEXT_MAX + 64]; snprintf(l_, sizeof(l_), __VA_ARGS__); log_line(l_); } while (0)

/* NOTIFY: show it, and log it. */
static int32_t notify(const char *text)
{
	int32_t res = vshlink_notify_vshtask(text);

	LOG("notify \"%s\" -> %d\n", text, (int)res);
	return res;
}

static int handle(vshlink_server_t *s, const vshlink_cmd_t *cmd, vshlink_reply_t *reply)
{
	switch (cmd->op) {
	case COMPANION_OP_RUNNING_MODE:
		reply->value = vshmain_get_running_mode();
		LOG("running mode -> %u\n", (unsigned)reply->value);
		return 1;
	}
	LOG("unknown command 0x%02x\n", cmd->op);
	return VSHLINK_UNHANDLED;
}

static void run(vsh_plugin_thread *t)
{
	s32 res;

	res = vshlink_server_open(&server, COMPANION_KEY, COMPANION_VERSION, buffer, sizeof(buffer), handle, NULL);
	LOG("vshcompanion plugin %d: command queue -> 0x%08x, running mode %u\n", COMPANION_VERSION, (unsigned)res,
	    vshmain_get_running_mode());
	if (res != 0)
		return;
	server.notify = notify;

	/* Take commands, looking at the stop flag at least every 200 ms. */
	while (!vshPluginShouldStop(t))
		vshlink_server_poll(&server, 200 * 1000);

	vshlink_server_close(&server);
	LOG("stopped\n");
}

int plugin_start(size_t args, void *argp)
{
	vshPluginThreadStart(&worker, run, 1000, 0x4000, "vshcompanion");
	return SYS_PRX_RESIDENT;
}

int plugin_stop(size_t args, void *argp)
{
	vshPluginThreadStop(&worker);
	return SYS_PRX_STOP_OK;
}
