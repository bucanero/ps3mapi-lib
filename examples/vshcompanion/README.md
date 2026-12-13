# vshcompanion: a program with its own VSH plugin

ps3mapi-lib's full vshlink example (see [docs/VSHLINK.md](../../docs/VSHLINK.md)):
a program that has the XMB show notifications for it, through a VSH plugin
it loads itself.

- `source/` – the program: loads `companion.sprx` (`vshlink_plugin_load`),
  connects (`vshlink_open`), keeps its video running, and asks the plugin
  for a notification on each button press (`vshlink_notify`).
- `plugin/` – the VSH plugin: vshlink's server (`vshlink_server_*`) with
  NOTIFY allowed and one command of its own (`COMPANION_OP_RUNNING_MODE`).
- `include/companion.h` – the keys and commands they share.

## Build

Needs a PSL1GHT with PRX support (to build the plugin: `prxgen`,
`lv2-prx.ld`, `libvsh`).

```bash
make pkg
```

builds ps3mapi-lib and its plugin library, the plugin, the program, and
`vshcompanion.pkg` (also `vshcompanion.gnpdrm.pkg`): `EBOOT.BIN`, with
`companion.sprx` in `USRDIR`.

## Run

Needs a console with Cobra, Mamba or PS3HEN (PS3MAPI loads the plugin).
Install the package and start "VSH companion - ps3mapi-lib example".

| button | what the plugin shows |
|---|---|
| cross | one short notification |
| circle | one long notification (sent to the plugin in 16-byte pieces) |
| triangle | two notifications, one right after the other |
| square | two notifications, 3 seconds apart |
| start | quit (as does quitting from the XMB) |

The background colour tells how it went: dark blue while starting, slowly
cycling colours once the plugin answered, pulsing red on a failure. It changes
every frame: the XMB draws notifications into the program's frame buffers,
so they only go away if the program keeps redrawing.

On exit the program unloads the plugin if it loaded it (it leaves one that
was loaded already, for example from the boot plugin list).

## Logs

- the program: `/dev_hdd0/game/VSHCMP001/USRDIR/vshcompanion.log`
- the plugin: `/dev_hdd0/game/VSHCMP001/USRDIR/companion.log`
- both also on `/dev_usb000/` when a USB drive is in

## Making your own

Copy this folder, then change in `include/companion.h` the two keys (they
must be unique to your program and plugin) and the commands, the APPID in
`Makefile` and the log paths in `plugin/source/main.c`. Add a `case` in the
plugin's `handle()` for each command, and call it from the program with
`vshlink_call` (numbers) or `vshlink_call_data` (a string or other bytes).
