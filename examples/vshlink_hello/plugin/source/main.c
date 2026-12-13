/* vshlink_hello plugin: allows NOTIFY and answers HELLO_OP_RUNNING_MODE.
   Built from PSL1GHT's templates/vsh-plugin; links -lps3mapi_vshlink_plugin -lvsh. */
#include <sys/moduleexport.h>
#include <vsh/vsh.h>
#include <vsh/plugin.h>
#include "vshlink_plugin.h"
#include "../../hello.h"

SYS_MODULE_INFO(vshlink_hello, 0, 1, 0);
SYS_MODULE_START(plugin_start);
SYS_MODULE_STOP(plugin_stop);

static vsh_plugin_thread worker;
static vshlink_server_t server;
static char buffer[256];

static int handle(vshlink_server_t *s, const vshlink_cmd_t *cmd, vshlink_reply_t *reply)
{
	switch (cmd->op) {
	case HELLO_OP_RUNNING_MODE:
		reply->value = vshmain_get_running_mode();
		return 1;
	}
	return VSHLINK_UNHANDLED;
}

static void run(vsh_plugin_thread *t)
{
	if (vshlink_server_open(&server, HELLO_KEY, HELLO_VERSION, buffer, sizeof(buffer), handle, NULL) != 0)
		return;
	server.notify = vshlink_notify_vshtask;
	while (!vshPluginShouldStop(t))
		vshlink_server_poll(&server, 200 * 1000);
	vshlink_server_close(&server);
}

int plugin_start(size_t args, void *argp)
{
	vshPluginThreadStart(&worker, run, 1000, 0x4000, "vshlink_hello");
	return SYS_PRX_RESIDENT;
}

int plugin_stop(size_t args, void *argp)
{
	vshPluginThreadStop(&worker);
	return SYS_PRX_STOP_OK;
}
