# vshlink: programs talking to their own VSH plugin (design draft)

Status: **design and working draft**, branch `vsh-companion`. Names are
working names. The protocol is the one used by PSL1GHT's earlier
`vshcompanion` sample and PKGi's background-download plugin (`pkgi_bgdl`),
which have run on HEN 4.84. Tested in RPCS3 (plugin loaded from a test
program against stand-ins for the XMB's exports) and on a console (HEN):
`examples/vshcompanion` loaded its plugin into a free slot through PS3MAPI,
connected, ran its own command and six notifications (including one sent in
pieces), disconnected and unloaded the plugin cleanly.

Examples:
- [`examples/vshcompanion`](../examples/vshcompanion) – the full example:
  program, plugin, `make pkg`, ready to install (see its README).
- [`examples/vshlink_hello`](../examples/vshlink_hello) – the smallest
  program/plugin pair (sources only).

## Why

Some things only work inside the XMB's process (VSH): XMB notifications,
the background download queue (`esecron`), installing packages
(`game_ext_plugin`), XMB navigation, and so on. A homebrew program runs in
the game process and cannot call them. It can, though, load a **VSH plugin
of its own** (Cobra/Mamba/HEN, through PS3MAPI) and ask that plugin to make
the calls for it.

Today every program that does this writes its own loader, its own IPC
protocol and its own plugin main loop. vshlink packages that once:

- **program side** (`libps3mapi.a`, header `ps3mapi_vshlink.h`): load the
  plugin, connect, send commands with data, wait for replies, disconnect,
  unload;
- **plugin side** (`libps3mapi_vshlink_plugin.a`, header
  `vshlink_plugin.h`): create the command queue, take commands, buffer
  their data, send replies; the plugin only writes a handler per command.

It belongs in ps3mapi-lib, not the PSL1GHT SDK: loading a VSH plugin needs
Cobra/Mamba/HEN's system call 8, the same requirement as the rest of this
library. What stays in PSL1GHT is generic: building PRX modules and VSH
plugins (`prxgen`, `libvsh`, `templates/vsh-plugin`) and the plain lv2 call
`sysEventPortConnectIpc()` (vshlink carries a fallback for older PSL1GHT).

## How it works

```
 program (game process)                       plugin (VSH process)
 ----------------------                       --------------------
 vshlink_plugin_load("…/myplugin.sprx")  -->  module_start: thread runs
                                              vshlink_server_open(KEY)
                                              while (!stop) vshlink_server_poll()
 vshlink_open(KEY, REPLY_KEY)
   port(IPC) --connect KEY------------------> command queue (key KEY)
   HELLO(reply_key) ------------------------> connects a port to REPLY_KEY
   reply queue (key REPLY_KEY) <------------- HELLO reply: version
 vshlink_call_data(OP, data, len)
   DATA x n (16 bytes each) ----------------> data buffer
   OP(arg=len) -----------------------------> handler(OP, data, len)
   <---------------------------------------- reply: result, value
 vshlink_close()   BYE --------------------->  drops the reply port
 vshlink_plugin_unload()                       module_stop: thread ends,
                                              vshlink_server_close()
```

lv2 event queues created with a nonzero key are shared between processes;
a port of type IPC (3) connects to one by its key (system call 140).

### Wire format (`vshlink_proto.h`)

An event is three 64-bit words:

| word | command | reply |
|---|---|---|
| data_1 | op (8 bits) · sequence (24 bits) · arg (32 bits) | same op and sequence · result (32 bits) |
| data_2 | argument or 8 data bytes | value (64 bits) |
| data_3 | argument or 8 more data bytes | value 2 (64 bits) |

Ops below 0x10 belong to vshlink:

| op | name | arg | data_2 / data_3 | reply |
|---|---|---|---|---|
| 0x01 | HELLO | protocol version | reply queue key | result 0, value = plugin version |
| 0x02 | DATA | offset | 16 bytes | none |
| 0x03 | BYE | – | – | none |
| 0x04 | NOTIFY | text length (text sent with DATA) | – | result of vshtask_notify |
| 0x10–0xFF | the plugin's own | its choice | its choice | its choice |

NOTIFY is built in because almost every plugin wants it; a plugin can turn
it off.

Data longer than the buffer: send it in a file and pass the path (PKGi's
background downloads do this with a request file).

### Keys

Each program/plugin pair needs its own two keys.
`VSHLINK_KEY('A','B','C','D','E','F','G', n)` makes one from 7 ASCII
characters and a number; use a prefix of your own
(title ID letters, app name). The plugin's command key and the program's
reply key must differ.

## Program side API (`ps3mapi_vshlink.h`)

```c
typedef struct vshlink { …; } vshlink_t;           /* caller-allocated */
typedef struct { int32_t result; uint64_t value, value2; } vshlink_reply_t;

/* Find the plugin in a VSH slot by file name, or load it into a free one. */
int  vshlink_plugin_load(const char *sprx_path, vshlink_plugin_t *plugin);
int  vshlink_plugin_unload(vshlink_plugin_t *plugin);  /* only if we loaded it */

int  vshlink_open(vshlink_t *l, uint64_t key, uint64_t reply_key, uint32_t timeout_ms);
int  vshlink_call(vshlink_t *l, uint8_t op, uint32_t arg, uint64_t d2, uint64_t d3,
                  vshlink_reply_t *reply, uint32_t timeout_ms);
int  vshlink_call_data(vshlink_t *l, uint8_t op, const void *data, uint32_t len,
                       vshlink_reply_t *reply, uint32_t timeout_ms);
int  vshlink_notify(vshlink_t *l, const char *text);
void vshlink_close(vshlink_t *l);
```

Return values: 0 or a negative `VSHLINK_E_*` (no PS3MAPI, no slot, load
failed, not connected, timeout) or an lv2 error.

## Plugin side API (`vshlink_plugin.h`)

```c
typedef int (*vshlink_handler_t)(vshlink_server_t *s, const vshlink_cmd_t *cmd,
                                 vshlink_reply_t *reply);   /* return 1 to reply */

int  vshlink_server_open(vshlink_server_t *s, uint64_t key, uint32_t version,
                         void *buffer, uint32_t size, vshlink_handler_t handler, void *user);
int  vshlink_server_poll(vshlink_server_t *s, uint32_t timeout_us);
void vshlink_server_close(vshlink_server_t *s);
```

The plugin keeps its own thread (PSL1GHT's `vshPluginThreadStart`) and
calls `vshlink_server_poll` in a loop, checking its stop flag between calls.
The server library uses only lv2 calls and `memcpy`/`memset` (from the
XMB's `stdc` through `libvsh`), so it links with `-nostdlib`.

## Behaviour

- **Several programs**: one connection at a time; a new HELLO replaces the
  old reply port (the last program wins).
- **Program dies without BYE**: the next reply fails (`ENOTCONN`/`ESRCH`),
  the server drops the port and waits for a new HELLO.
- **Plugin already loaded** (boot plugin list, or a program that crashed):
  `vshlink_plugin_load` finds it by file name and does not load it twice;
  `vshlink_plugin_unload` then leaves it.
- **Version check**: HELLO carries the protocol version both ways; a
  mismatch fails `vshlink_open` with `VSHLINK_E_VERSION`.
- **Notifications over a program** only show while the program keeps
  drawing frames (the XMB draws them into the program's frame buffers).

## Build and install

- `make` builds `libps3mapi.a` (now with `vshlink.c`) as before.
- `make plugin-lib` builds `libps3mapi_vshlink_plugin.a`; any PSL1GHT will
  do for the library itself, but the plugin that uses it needs PSL1GHT with
  PRX support (`templates/vsh-plugin`).
- `make install` also copies `ps3mapi_vshlink.h`, `vshlink_proto.h`,
  `vshlink_plugin.h` and the plugin library.

## Open points

- Name (`vshlink`?), and whether NOTIFY stays built in.
- A ready-made "standard" plugin (notify, install package, queue
  download) that programs can ship without writing one, versus examples only.
- Larger payloads: keep "send a file path", or add a shared-memory option.
- Several programs at once (one reply port per program, keyed by pid).
