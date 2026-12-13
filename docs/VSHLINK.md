# vshlink: talking to your own VSH plugin

Some things only work inside the XMB's process (VSH): XMB notifications,
the background download queue, package installation, XMB navigation and so
on. A homebrew program runs in the game process and can't call them. It can,
though, load a **VSH plugin of its own** through PS3MAPI and ask that plugin
to make the calls for it.

vshlink is the plumbing for that, split into two parts:

| side | library | header | does |
|---|---|---|---|
| program | `libps3mapi.a` | `ps3mapi_vshlink.h` | load the plugin, connect, send commands and data, wait for replies, disconnect, unload |
| plugin | `libps3mapi_vshlink_plugin.a` | `vshlink_plugin.h` | own the command queue, collect data, call your handler, send replies |

Both share `vshlink_proto.h` (wire format, keys, error codes).

**Requirements:** Cobra, Mamba or PS3HEN (PS3MAPI) on the console. To build
the plugin you need a PSL1GHT with PRX support (`prxgen`, `libvsh`,
`templates/vsh-plugin`).

**Status:** tested in RPCS3 and on a PS3 (HEN 4.84 + PS3MAPI) with
[`examples/vshcompanion`](../examples/vshcompanion) and with PKGi's
background download plugin.

## Examples

- [`examples/vshcompanion`](../examples/vshcompanion): the complete example.
  It has a program, a plugin and `make pkg`, and is ready to install (see
  its README).
- [`examples/vshlink_hello`](../examples/vshlink_hello): the smallest
  program and plugin pair (sources only).

## How it works

```
 program (game process)                       plugin (VSH process)
 ----------------------                       --------------------
 vshlink_plugin_load("…/myplugin.sprx")  -->  module_start: thread runs
                                              vshlink_server_open(KEY)
                                              loop: vshlink_server_poll()
 vshlink_open(KEY, REPLY_KEY)
   IPC port --connect KEY-------------------> command queue (KEY)
   HELLO(REPLY_KEY) ------------------------> connects a port to REPLY_KEY
   reply queue (REPLY_KEY) <----------------- HELLO reply: plugin version
 vshlink_call_data(OP, data, len)
   DATA x n (16 bytes each) ----------------> plugin's buffer
   OP(arg = len) ---------------------------> handler(cmd)
   <---------------------------------------- reply: result, value, value2
 vshlink_close()   BYE --------------------->  drops the reply port
 vshlink_plugin_unload()                       module_stop: thread ends,
                                              vshlink_server_close()
```

The lv2 event queues are created with a nonzero key, which makes them
visible to other processes. An IPC event port (type 3) connects to one by
its key (system call 140).

## Wire format

Every message is one lv2 event made of three 64-bit words:

| word | command | reply |
|---|---|---|
| data_1 | op (8 bits) · sequence (24 bits) · arg (32 bits) | same op and sequence · result (32 bits) |
| data_2 | argument, or 8 data bytes | value |
| data_3 | argument, or 8 more data bytes | value2 |

Ops 0x00–0x0F belong to vshlink. Plugins use `VSHLINK_OP_USER` (0x10) and up:

| op | name | arg | data_2 / data_3 | reply |
|---|---|---|---|---|
| 0x01 | HELLO | protocol version (`VSHLINK_PROTOCOL`) | reply queue key | result 0 or `VSHLINK_E_VERSION`, value = plugin version |
| 0x02 | DATA | offset into the buffer | 16 data bytes | none |
| 0x03 | BYE | – | – | none |
| 0x04 | NOTIFY | text length (text sent as DATA) | – | result of the notification |
| 0x10–0xFF | the plugin's own | plugin-defined | plugin-defined | plugin-defined |

A command that follows DATA events carries the data length in `arg`.
Data that doesn't fit the plugin's buffer is cut off, and the handler sees
`cmd->truncated`. For bigger payloads, write a file and send its path. PKGi
does this with its download request file.

### Keys

Each program and plugin pair needs two keys of its own: the plugin's
command key and the program's reply key, which must differ.
`VSHLINK_KEY('A','B','C','D','E','F','G', n)` builds a key from 7 ASCII
characters and a number. Pick a prefix of your own (title ID letters, app
name), for example `VSHLINK_KEY('V','S','H','C','O','M','P',1)` and
`VSHLINK_KEY('V','C','R','E','P','L','Y',1)`.

### Errors

Functions return 0, an lv2 error, or one of these:

| code | name | meaning |
|---|---|---|
| 0x80F10001 | `VSHLINK_E_NO_PS3MAPI` | no Cobra/Mamba/HEN PS3MAPI |
| 0x80F10002 | `VSHLINK_E_NO_SLOT` | no free VSH plugin slot |
| 0x80F10003 | `VSHLINK_E_LOAD` | the plugin didn't load |
| 0x80F10004 | `VSHLINK_E_CONNECT` | no plugin queue with that key, or not connected |
| 0x80F10005 | `VSHLINK_E_TIMEOUT` | no reply in time |
| 0x80F10006 | `VSHLINK_E_VERSION` | protocol versions differ |
| 0x80F10007 | `VSHLINK_E_TOO_LONG` | data longer than the plugin's buffer (reserved) |
| 0x80F10008 | `VSHLINK_E_UNSUPPORTED` | the plugin doesn't handle this op |

## Program side (`ps3mapi_vshlink.h`)

```c
vshlink_plugin_t plugin;
vshlink_t conn;
vshlink_reply_t reply;

if (vshlink_plugin_load("/dev_hdd0/game/MYAPP0001/USRDIR/myplugin.sprx", &plugin) == 0 &&
    vshlink_open(&conn, MY_KEY, MY_REPLY_KEY, 5000) == 0) {
    vshlink_notify(&conn, "Hello from my app");
    vshlink_call_data(&conn, MY_OP_INSTALL, path, strlen(path) + 1, &reply, 10000);
    vshlink_close(&conn);
}
vshlink_plugin_unload(&plugin);
```

| function | does |
|---|---|
| `vshlink_plugin_load(path, &plugin)` | finds the plugin in a VSH slot by path, or loads it into a free slot |
| `vshlink_plugin_unload(&plugin)` | unloads it, only if `vshlink_plugin_load` loaded it; on failure the handle is kept so you can retry |
| `vshlink_open(&conn, key, reply_key, timeout_ms)` | connects (retrying while the plugin starts) and sends HELLO |
| `vshlink_plugin_version(&conn)` | the plugin's version from the HELLO reply |
| `vshlink_call(&conn, op, arg, d2, d3, &reply, timeout_ms)` | sends a command and waits for its reply |
| `vshlink_send(&conn, op, arg, d2, d3)` | sends a command without waiting |
| `vshlink_call_data(&conn, op, data, len, &reply, timeout_ms)` | sends `len` bytes as DATA, then the command, and waits |
| `vshlink_notify(&conn, text)` | shows an XMB notification (the plugin must allow NOTIFY) |
| `vshlink_close(&conn)` | sends BYE and frees the queue and port |

When a call returns 0, the plugin's own result is in `reply.result`.
Otherwise `reply` is left untouched. Timeouts are measured from the call,
however many stale replies are read and dropped while waiting.

## Plugin side (`vshlink_plugin.h`)

```c
static uint8_t buffer[1024];
static vshlink_server_t server;

static int handle(vshlink_server_t *s, const vshlink_cmd_t *cmd, vshlink_reply_t *reply)
{
    switch (cmd->op) {
    case MY_OP_INSTALL:               /* data: cmd->data, cmd->len */
        reply->result = install(cmd->data);
        return 1;                     /* send the reply */
    }
    return VSHLINK_UNHANDLED;         /* answers VSHLINK_E_UNSUPPORTED */
}

static void run(vsh_plugin_thread *t)
{
    if (vshlink_server_open(&server, MY_KEY, 1, buffer, sizeof(buffer), handle, NULL) != 0)
        return;
    server.notify = vshlink_notify_vshtask;   /* allow NOTIFY */
    while (!vshPluginShouldStop(t))
        vshlink_server_poll(&server, 200 * 1000);
    vshlink_server_close(&server);
}
```

| function | does |
|---|---|
| `vshlink_server_open(&s, key, version, buf, size, handler, user)` | creates the command queue (EEXIST: another plugin uses the key) |
| `vshlink_server_poll(&s, timeout_us)` | waits for one event and handles it; returns `ETIMEDOUT` when none came |
| `vshlink_server_reply(&s, op, seq, &reply)` | sends a reply later, for handlers that answer asynchronously |
| `vshlink_server_close(&s)` | drops the connection and destroys the queue |

The handler returns 1 to send `*reply`, 0 to send nothing, or
`VSHLINK_UNHANDLED`. The data buffer always ends with a 0 byte after
`cmd->len` bytes, so text can be used directly.

NOTIFY is off by default: set `server.notify` to `vshlink_notify_vshtask`
(libvsh's `vshtask_notify`) or to your own function.

The plugin library uses only lv2 calls and `memcpy`/`memset` (the XMB's
`stdc`, through libvsh), so it links into a `-nostdlib` plugin. Keep your
own thread (PSL1GHT's `vshPluginThreadStart`) and check the stop flag
between polls.

## Behaviour

- **One program at a time:** a new HELLO replaces the previous reply port,
  so the last program to connect wins. The plugin then ignores every other
  event from the replaced program (its BYE included, so it can't cut off
  the new one), and its calls time out. Events sent before any HELLO are
  ignored too. The plugin tells programs apart by the event source of
  their port.
- **Data belongs to one command:** DATA events carry the sequence number of
  the command that follows them. A command only sees data sent with its
  own sequence, so data left over from a failed `vshlink_call_data` is
  never handed to a later command.
- **Program exits without BYE:** the next reply fails, the server drops the
  port and waits for a new HELLO.
- **Plugin already loaded** (boot plugin list, or left over after a crash):
  `vshlink_plugin_load` finds it by path and doesn't load it twice, and
  `vshlink_plugin_unload` leaves it in place.
- **Version mismatch:** the plugin answers HELLO with `VSHLINK_E_VERSION`
  and `vshlink_open` fails.
- **Notifications over a running program** only show while the program
  keeps drawing frames, because the XMB draws them into its frame buffers.

## Build and install

- `make` builds `libps3mapi.a`, which includes the program side.
- `make plugin-lib` builds `libps3mapi_vshlink_plugin.a`.
- `make install` builds both and copies them to `$PORTLIBS/lib`, along with
  `ps3mapi_vshlink.h`, `vshlink_proto.h` and `vshlink_plugin.h` in
  `$PORTLIBS/include`.

A plugin links with
`-L$(PORTLIBS)/lib -lps3mapi_vshlink_plugin -llv2 -lvsh -lgcc`; see
`examples/vshcompanion/plugin/Makefile`.

## Open points

- A ready-made "standard" plugin (notify, install package, queue download)
  that programs could ship without writing their own.
- Larger payloads: keep "send a file path", or add a shared-memory option.
- Several programs at once (one reply port per program).
