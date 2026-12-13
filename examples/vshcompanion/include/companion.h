/*
 * vshcompanion: what the program and its VSH plugin share (see README.md).
 * The protocol itself is vshlink's (vshlink_proto.h, docs/VSHLINK.md).
 */
#ifndef __COMPANION_H__
#define __COMPANION_H__

#include "vshlink_proto.h"

/* Any nonzero values, unique to this program and plugin. */
#define COMPANION_KEY          VSHLINK_KEY('V','S','H','C','O','M','P', 1)   /* the plugin's command queue */
#define COMPANION_REPLY_KEY    VSHLINK_KEY('V','C','R','E','P','L','Y', 1)   /* the program's reply queue */

#define COMPANION_VERSION      2
#define COMPANION_TEXT_MAX     256      /* the plugin's data buffer, with the final 0 */

/* The plugin's own commands (NOTIFY is vshlink's). */
enum companion_op {
	/* Reply value: the XMB's running mode (vshmain_get_running_mode). */
	COMPANION_OP_RUNNING_MODE = VSHLINK_OP_USER,
};

#endif
