/* vshlink_hello program: load the plugin, show a notification, ask the XMB's
   running mode, unload.  Links -lps3mapi.  (A notification shows over a
   program only while it draws frames; a real program keeps its video going.) */
#include <stdio.h>
#include "ps3mapi_vshlink.h"
#include "../hello.h"

#define PLUGIN "/dev_hdd0/game/VLHELLO01/USRDIR/vshlink_hello.sprx"

int main(int argc, char *argv[])
{
	vshlink_plugin_t plugin;
	vshlink_t link;
	vshlink_reply_t reply;
	int res;

	res = vshlink_plugin_load(PLUGIN, &plugin);
	printf("load -> 0x%08x (slot %d, loaded %d)\n", res, plugin.slot, plugin.loaded);
	if (res != 0)
		return 1;

	res = vshlink_open(&link, HELLO_KEY, HELLO_REPLY_KEY, 5000);
	printf("open -> 0x%08x, plugin version %u\n", res, res == 0 ? vshlink_plugin_version(&link) : 0);
	if (res == 0) {
		printf("notify -> 0x%08x\n", vshlink_notify(&link, "Hello from vshlink"));
		res = vshlink_call(&link, HELLO_OP_RUNNING_MODE, 0, 0, 0, &reply, 2000);
		printf("running mode -> 0x%08x, result 0x%08x, mode %llu\n", res, reply.result,
		       (unsigned long long)reply.value);
		vshlink_close(&link);
	}

	printf("unload -> 0x%08x\n", vshlink_plugin_unload(&plugin));
	return 0;
}
