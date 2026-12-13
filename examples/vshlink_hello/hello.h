/* The example's keys and commands, shared by the program and its plugin. */
#ifndef HELLO_H
#define HELLO_H
#include "vshlink_proto.h"

#define HELLO_KEY        VSHLINK_KEY('V','L','H','E','L','L','O', 1)   /* the plugin's queue */
#define HELLO_REPLY_KEY  VSHLINK_KEY('V','L','R','E','P','L','Y', 1)   /* the program's queue */
#define HELLO_VERSION    1

enum {
	HELLO_OP_RUNNING_MODE = VSHLINK_OP_USER,   /* reply value: vshmain_get_running_mode() */
};
#endif
