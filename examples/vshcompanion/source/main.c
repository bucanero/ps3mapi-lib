/*
 * vshcompanion: a program that has the XMB do something for it, through a
 * VSH plugin of its own (plugin/), using ps3mapi-lib's vshlink
 * (ps3mapi_vshlink.h).  The XMB's functions, such as its notifications, are
 * in the XMB's process, out of a program's reach; the plugin runs there and
 * takes commands from the program.
 *
 *   1. Load companion.sprx into a free VSH plugin slot (Cobra/Mamba/HEN's
 *      PS3MAPI), unless it is loaded already.  Without PS3MAPI the program
 *      still looks for it: it may be in the boot plugin list.
 *   2. Connect to the plugin and ask the XMB's running mode.
 *   3. Keep showing frames (notifications show over a program only while
 *      its video runs), and have the plugin show a notification when a
 *      button is pressed:
 *        cross     one short notification
 *        circle    one long notification (sent to the plugin in pieces)
 *        triangle  two short notifications, one right after the other
 *        square    two short notifications, 3 seconds apart
 *        start     quit (as does quitting from the XMB's menu)
 *   4. Say goodbye and, if this program loaded the plugin, unload it.
 *
 * The screen's colour says how it went: dark blue while working, slowly
 * cycling colours once the plugin answered, pulsing red when something failed
 * (the log says what).  The colours change every frame so that it is plain
 * the screen is being redrawn.
 *
 * Every step is logged, synced to disk, to vshcompanion.log in the program's
 * folder and on /dev_usb000/.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <io/pad.h>
#include <sysutil/sysutil.h>
#include "ps3mapi_vshlink.h"
#include "companion.h"
#include "display.h"

/* For testing without a pad (RPCS3): press these buttons at these frames. */
#ifdef COMPANION_SCRIPT
static const struct { u32 frame, buttons; } script[] = { COMPANION_SCRIPT };
#endif

#define COLOUR_WORKING 0x203060

/* Connected: a dark hue that goes round the colour wheel every 6 seconds. */
static u32 colour_ok(u32 frame)
{
	u32 step = frame % 360, part = step % 60, up = part * 0x90 / 60, down = 0x90 - up;

	switch (step / 60) {
	case 0:  return 0x900000 | (up << 8);         /* red to yellow */
	case 1:  return (down << 16) | 0x009000;      /* yellow to green */
	case 2:  return 0x009000 | up;                /* green to cyan */
	case 3:  return (down << 8) | 0x000090;       /* cyan to blue */
	case 4:  return (up << 16) | 0x000090;        /* blue to magenta */
	default: return 0x900000 | down;              /* magenta to red */
	}
}

/* Failed: red, pulsing once a second. */
static u32 colour_failed(u32 frame)
{
	u32 part = frame % 60, level = 0x50 + (part < 30 ? part : 60 - part) * 4;

	return level << 16;
}

/* ------------------------------------------------------------------------- */

static char log_path[300];
static const char *usb_log = "/dev_usb000/vshcompanion.log";

static void write_synced(const char *path, const char *text, int truncate)
{
	s32 fd;
	u64 written;

	if (sysLv2FsOpen(path, SYS_O_WRONLY | SYS_O_CREAT | (truncate ? SYS_O_TRUNC : SYS_O_APPEND), &fd, 0666, NULL, 0))
		return;
	sysLv2FsWrite(fd, text, strlen(text), &written);
	sysLv2FsFsync(fd);
	sysLv2FsClose(fd);
}

static void log_line(const char *fmt, ...)
{
	char line[400];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	printf("%s", line);
	write_synced(log_path, line, 0);
	write_synced(usb_log, line, 0);
}

/* ------------------------------------------------------------------------- */
/* Buttons. */

/* The digital buttons, as (pad data word 2 << 8) | word 3. */
#define BUTTON_START    0x0800
#define BUTTON_TRIANGLE 0x0010
#define BUTTON_CIRCLE   0x0020
#define BUTTON_CROSS    0x0040
#define BUTTON_SQUARE   0x0080

static volatile int quit_requested;

static void sysutil_callback(u64 status, u64 param, void *user)
{
	if (status == SYSUTIL_EXIT_GAME)
		quit_requested = 1;
}

/* The buttons pressed since the last call, on any pad. */
static u32 buttons_pressed(u32 frame)
{
	static u32 held[MAX_PADS];
	padInfo info;
	padData data;
	u32 port, pressed = 0;

#ifdef COMPANION_SCRIPT
	for (port = 0; port < sizeof(script) / sizeof(script[0]); port++)
		if (script[port].frame == frame)
			pressed |= script[port].buttons;
#endif
	if (ioPadGetInfo(&info) != 0)
		return pressed;
	for (port = 0; port < MAX_PADS && port < info.max; port++) {
		u32 now;

		if (!info.status[port] || ioPadGetData(port, &data) != 0 || data.len == 0)
			continue;
		now = ((u32)(data.button[2] & 0xff) << 8) | (data.button[3] & 0xff);
		pressed |= now & ~held[port];
		held[port] = now;
	}
	return pressed;
}

/* After a failure: show frames until any button (or the XMB's quit). */
static void wait_for_button(void)
{
	u32 frame;

	for (frame = 0; !quit_requested && !buttons_pressed(frame); frame++) {
		sysUtilCheckCallback();
		display_fill(colour_failed(frame));
		display_flip();
	}
}

/* ------------------------------------------------------------------------- */

static vshlink_t companion;	/* the connection to the plugin */

static int notify(u32 frame, const char *what, const char *text)
{
	int res = vshlink_notify(&companion, text);

	log_line("frame %u: %s -> 0x%08x\n", frame, what, (unsigned)res);
	return res == 0;
}

/* Show frames; each button press has the plugin show notifications. */
static int run(void)
{
	char text[COMPANION_TEXT_MAX];
	u32 frame, pressed, count = 0, delayed_at = 0;
	int ok = 1;

	log_line("ready: cross short, circle long, triangle two at once, square two 3 s apart, start quits\n");
	for (frame = 0; !quit_requested; frame++) {
		sysUtilCheckCallback();
		pressed = buttons_pressed(frame);
		if (pressed & BUTTON_START) {
			log_line("frame %u: start pressed\n", frame);
			return ok;
		}
		if (pressed & BUTTON_CROSS) {
			snprintf(text, sizeof(text), "vshcompanion %u: short", ++count);
			ok &= notify(frame, "cross, short", text);
		}
		if (pressed & BUTTON_CIRCLE) {
			snprintf(text, sizeof(text), "vshcompanion %u: this text is longer than one event, so it went "
				 "to the XMB in several pieces and came back as one notification.", ++count);
			ok &= notify(frame, "circle, long", text);
		}
		if (pressed & BUTTON_TRIANGLE) {
			snprintf(text, sizeof(text), "vshcompanion %u: first of two", ++count);
			ok &= notify(frame, "triangle, first", text);
			snprintf(text, sizeof(text), "vshcompanion %u: second of two", ++count);
			ok &= notify(frame, "triangle, second", text);
		}
		if (pressed & BUTTON_SQUARE) {
			snprintf(text, sizeof(text), "vshcompanion %u: first, next in 3 s", ++count);
			ok &= notify(frame, "square, first", text);
			delayed_at = frame + 3 * 60;
		}
		if (delayed_at && frame == delayed_at) {
			snprintf(text, sizeof(text), "vshcompanion %u: second, 3 s later", ++count);
			ok &= notify(frame, "square, second", text);
			delayed_at = 0;
		}
		display_fill(ok ? colour_ok(frame) : colour_failed(frame));
		display_flip();
	}
	log_line("frame %u: the XMB asked the program to quit\n", frame);
	return ok;
}

/* ------------------------------------------------------------------------- */

int main(int argc, char *argv[])
{
	char dir[256], path[300];
	vshlink_plugin_t plugin;
	vshlink_reply_t reply;
	int res, ok;

	/* The program's own folder: the package's USRDIR. */
	snprintf(dir, sizeof(dir), "%s", argc > 0 && argv[0] ? argv[0] : "/dev_hdd0/game/VSHCMP001/USRDIR/EBOOT.BIN");
	if (strrchr(dir, '/'))
		*strrchr(dir, '/') = 0;
	snprintf(log_path, sizeof(log_path), "%s/vshcompanion.log", dir);
	snprintf(path, sizeof(path), "%s/companion.sprx", dir);
	write_synced(log_path, "", 1);
	write_synced(usb_log, "", 1);
	log_line("vshcompanion %d\nplugin: %s\n", COMPANION_VERSION, path);

	/* 0. Video on, so the program is on screen while the plugin works. */
	res = display_init();
	log_line("video -> %d\n", res);
	ioPadInit(7);
	sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, sysutil_callback, NULL);
	display_fill(COLOUR_WORKING);
	display_flip();

	/* 1. Load the plugin, unless it is loaded already. */
	res = vshlink_plugin_load(path, &plugin);
	if (res == 0)
		log_line("plugin in slot %d (%s)\n", plugin.slot, plugin.loaded ? "loaded now" : "loaded already");
	else if (res == VSHLINK_E_NO_PS3MAPI)
		log_line("no PS3MAPI: looking for the plugin anyway (boot plugin list)\n");
	else {
		log_line("plugin load -> 0x%08x\nRESULT: LOAD FAILED\n", (unsigned)res);
		wait_for_button();
		display_exit();
		return 0;
	}

	/* 2. Connect and ask the XMB's running mode. */
	res = vshlink_open(&companion, COMPANION_KEY, COMPANION_REPLY_KEY, 5000);
	log_line("open -> 0x%08x\n", (unsigned)res);
	ok = res == 0;
	if (ok) {
		res = vshlink_call(&companion, COMPANION_OP_RUNNING_MODE, 0, 0, 0, &reply, 2000);
		log_line("hello: plugin version %u, XMB running mode %llu (call 0x%08x)\n", vshlink_plugin_version(&companion),
			 (unsigned long long)reply.value, (unsigned)res);
		ok = res == 0 && reply.result == 0;
	}

	/* 3. Notifications on request, over the program's screen. */
	if (ok)
		ok = run();
	else
		wait_for_button();

	/* 4. Goodbye; unload the plugin if this program loaded it. */
	vshlink_close(&companion);
	if (plugin.loaded) {
		int slot = plugin.slot;

		res = vshlink_plugin_unload(&plugin);
		log_line("unload slot %d -> 0x%08x\n", slot, (unsigned)res);
	}
	log_line("RESULT: %s\n", ok ? "OK" : "FAILED");
	display_exit();
	return 0;
}
