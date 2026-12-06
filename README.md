# BBC Micro on the RP2350

<img src="docs/presto/presto-beebjit-elite.webp" width="480" alt="The Presto on a desk beside a mug, running Elite: the Cobra Mk III turning on the title screen">

> [!TIP]
> Also for the Presto: [**rp2350-8-bit-retro**](https://github.com/andriodious/rp2350-8-bit-retro),
> A multi-machine emulator platform for Pimoroni Presto, bringing the BBC Model B, BBC Master 128 and Commodore 64 together on one RP2350 board.

**The ultimate retro nerd desk toy.** A cycle-accurate **BBC Model B** or **BBC Master 128**, running on a
single $1.20 [Raspberry Pi RP2350](https://www.raspberrypi.com/products/rp2350/) chip in a
[Pimoroni Presto](https://shop.pimoroni.com/products/presto): a 480×480 touchscreen with WiFi and an SD
card slot. Power it on and it boots straight into Elite; from a phone, tablet or laptop you can load
other discs and type on the machine's own keyboard over WiFi.

- **Two machines, one build each:** the Model B on [beebjit](https://github.com/scarybeasts/beebjit)
  (Chris Evans' emulator, ported to the RP2350 with a new JIT), or the Master 128 on
  [Kieran Connell's](https://github.com/kieranhj) cycle-stepped emulator.
- **Real speed with room to spare:** Elite runs at the real machine's speed with each core mostly idle
  (Model B: 10% / 11%; Master: 44% / 33%).
- **Standalone:** no computer needed once it's flashed. Games save to the built-in disc and keep their
  saves through a power-off.
- **Extras:** the BBC's sound on the Presto's speaker, and the LEDs on its back lit with what's on screen.

| | | |
|---|---|---|
| ![Elite on the Model B](docs/presto/shot-beeb-elite.png) | ![Prince of Persia on the Master](docs/master/shot-pop.png) | ![Stunt Car Racer on the Master](docs/master/shot-scr.png) |
| Model B: Elite (flicker-free) | Master 128: Prince of Persia | Master 128: Stunt Car Racer |

## Install on a Presto

Build the firmware first ([Quick start](#quick-start-building-it-yourself)), then:

1. Plug the Presto into your computer with a USB-C cable. Hold **BOOT** on the back, tap **RESET**, then let go:
   a drive called **RP2350** appears.
2. Drag `build-dual-boot/presto_dual_boot.uf2` onto that drive. The Presto restarts by itself.

It boots the BBC Master 128 into [Mark Moxon's flicker-free Elite](https://elite.bbcelite.com/). The BBC Model B, with its own
flicker-free Elite, is one click away on the [web panel](#web-panel---httpbeeblocal) once the Presto is on your
WiFi. Elite is © Ian Bell and David Braben; this repository doesn't contain it (`setup.sh` downloads
Mark Moxon's builds when you build).

## Quick start (building it yourself)

You need a [Pimoroni Presto](https://shop.pimoroni.com/products/presto), a USB-C cable and a computer
with Git (Linux, macOS, or Windows with Git Bash).

```sh
git clone https://github.com/8bitkick/rp2350-bbc-micro.git && cd rp2350-bbc-micro
scripts/setup.sh              # both machines -> build-dual-boot/presto_dual_boot.uf2
```

It needs your own [system files](#roms) in `roms/` first. `setup.sh` fetches
the rest (the Arm toolchain, the Pico SDK and Elite) and builds the [dual-boot firmware](docs/dual-boot.md): the BBC Model B and the BBC Master 128
in one `.uf2`, with the choice between them on the [web panel](#web-panel---httpbeeblocal). Add
`--apt` on Debian, Ubuntu or Raspberry Pi OS to install the host packages first. Sound and the LEDs
are on in it, and switched on the panel.

One machine on its own:

```sh
scripts/setup.sh --beeb       # BBC Model B  -> build/presto_beebjit.uf2
scripts/setup.sh --master     # BBC Master   -> build-master/presto_master.uf2
```

The Master boots Elite by default; `--master --disc=pop-beeb.ssd` builds in Prince of Persia instead
(also `bs-scr-beeb.ssd` Stunt Car Racer, `arcadians.ssd`, `bs-twisted.ssd`, `EvilIn11.ssd`, or your own).
On one machine's build, sound and the LEDs are [build options](#build-options), off by default.

To flash it: hold **BOOT** on the Presto, tap **RESET**, and copy the `.uf2` onto the **RP2350** drive
that appears (or add `--flash` to `setup.sh`). It reboots into Elite.

Then put it on your WiFi, once, with the Presto plugged in over USB:

1. Copy [`tools/secrets.example.py`](tools/secrets.example.py) to `secrets.py` and fill in your network
   name and password (`secrets.py` is ignored by git).
2. Run `python3 tools/presto.py wifi secrets.py`. The Presto saves them in its flash and restarts by
   itself (the machine reboots too). It remembers them through power-offs and new firmware.
3. Give it 10–20 seconds to join: the machine is back at once, and the WiFi connects in the
   background (it retries every 15 seconds if it can't). `python3 tools/presto.py net` shows the link
   and its address.
4. Open **[http://beeb.local/](http://beeb.local/)** in a browser on the same network (or the address
   `net` shows, if your network doesn't do `.local` names).

## Web panel - [http://beeb.local/](http://beeb.local/)

| Model B | Master 128 |
|---|---|
| <img src="docs/presto/web-panel.png" width="400" alt="The web panel in dark mode with a Model B keyboard and its LEDs"> | <img src="docs/presto/web-panel-master.png" width="400" alt="The web panel for the Master 128: status, disc loading and the Master keyboard with its numeric keypad"> |

- **Keyboard:** the machine's own, a Model B's or a Master 128's with its numeric keypad, with live
  CAPS LOCK and SHIFT LOCK lights; or type on your own keyboard, or send a line of text.
- **Discs:** the disc in the drive on one line, with **Boot**. **Download game** offers ten classics from the
  [Stairway to Hell](https://www.stairwaytohell.com/) archive, or searches all 1,600 of its discs, as
  [jsbeeb](https://github.com/mattgodbolt/jsbeeb) does (your browser fetches them from the archive's
  mirror). Or drop in a `.ssd`, `.dsd` or `.zip` (or a link to one), or pick one from the SD card.
  (`python3 tools/presto.py restore` forgets what games saved to the built-in disc.)
- **Sound:** with `-DSOUND=ON`, turn it on (it starts off) and set the volume.
- **System:** **Turbo** runs flat out; **Sound** and its volume with `-DSOUND=ON`, **LEDs** (on the back) and
  their brightness with `-DAMBIENT=ON`.
- **Status:** each core's load, the clock and the chip temperature; ⚙ opens the [API](docs/api.md).
- **Plugin:** a plugin installed alongside the machine (such as the
  [Elite agent](https://github.com/8bitkick/elite-agent)): its state, its log and its own panel, or one
  line to install one.

## Architecture

The combined firmware (`scripts/build-dual-boot.sh`) holds both machines and an optional plugin in one
flash. At power on a small launcher boots the machine you chose last, and that machine runs the
plugin alongside it:

```
 Boot ROM
    │
    ▼
┌─ QSPI flash · 16 MB ─────────────────────────────────────────────────────────┐
│ 0x000000  launcher            reads the chosen machine, chains into its slot │
│ 0x008000  slot 0 · 4 MB       BBC Master 128: Kieran Connell's emulator      │
│ 0x408000  slot 1 · 4 MB       BBC Model B: beebjit with its Thumb-2 JIT      │
│ 0xE00000  slot 2 · 1 MB       the plugin, e.g. elite-agent (optional)        │
│ 0xF00000  shared              save discs, settings, WiFi network             │
└───────────────┬─────────────────────────────────────────┬────────────────────┘
                │ the chosen slot,                        │ the plugin, checked
                │ mapped to 0x10000000                    │ and run in place
                ▼                                         ▼
┌─ RP2350 · 2 × Cortex-M33 · 250 MHz ──────────────────────────────────────────┐
│ ┌─ Core 0 ────────────────────────────┐        ┌─ Core 1 ─────────────────┐  │
│ │ the BBC: CPU, VIAs, CRTC, disc      │ video  │ renderer: video into the │  │
│ │ paced to real time                  │ ─────► │ panel's rows             │  │
│ │ USB, web server, WiFi, SD card      │        │ sound, LEDs              │  │
│ │ the plugin's frame, between frames  │        │                          │  │
│ └─────────────────────────────────────┘        └──────────────────────────┘  │
│ SRAM 520 KB   the machine, the framebuffer; the plugin's RAM (Master)        │
│ PSRAM 8 MB    ROMs, sideways RAM, discs; the Model B's JIT code              │
└───────┬─────────────────────┬─────────────────┬─────────────────┬────────────┘
        ▼                     ▼                 ▼                 ▼
  480×480 panel         WiFi: web panel     USB serial         SD card
  (PIO + DMA)           (keys, discs, plugin)  (presto.py)        (discs)
```

- **The launcher** reads the chosen machine from the settings sector and has the boot ROM chain
  into that machine's slot. Each machine is a plain single-machine build, mapped to `0x10000000`
  as if it were alone in the flash. The panel's Machine switch saves a new choice and restarts.
- **The plugin** is an RP2350 program built on its own against `src/common/app_api.h`, and installed
  into slot 2 over WiFi or USB. Core 0 calls it between frames. It reads the BBC's RAM and presses
  its keys, and on the Master it gets as much SRAM as it needs, up to 72 KB (the rest goes to the heap). A plugin that hangs or faults twice in
  a row is turned off at the next boot. Core 0's stack is guarded by the M33's stack limit: a plugin
  that overflows it faults at once, the board restarts by itself and the plugin is turned off, saying why.
- **The shared area** sits outside every image, so the save discs, the WiFi network and the
  settings survive flashing any `.uf2`.

[docs/dual-boot.md](docs/dual-boot.md) has the details: the partition table, how it boots, the plugin's
header and rules, and how to get back from a bad flash.

## How it works

- **[docs/beebjit.md](docs/beebjit.md):** the Model B. Porting beebjit to the RP2350, its Thumb-2 JIT,
  how it was made about 9× faster than real time with an AI coding agent in the loop, and the test harness.
- **[docs/master/README.md](docs/master/README.md):** the Master 128. Kieran Connell's emulator on the
  Presto, the hardest Master games and demos measured, and why the Master isn't on beebjit.
- **[docs/api.md](docs/api.md):** the HTTP API behind the web panel, for your own scripts (the panel's ⚙
  opens it).
- **[docs/cores.md](docs/cores.md):** which core does what on each machine, with the measured load.
- **[docs/porting-a-board.md](docs/porting-a-board.md):** adding another RP2350 board.

## Building from source

```sh
git clone https://github.com/8bitkick/rp2350-bbc-micro.git
cd rp2350-bbc-micro
scripts/setup.sh            # add --apt on Debian / Ubuntu / Raspberry Pi OS to install the host packages
```

On Windows, run it from Git Bash, with CMake and Ninja installed; it also fetches prebuilt
`pioasm` and `picotool`. To keep the toolchain and SDK (1.6 GB) somewhere else, such as outside a
synced folder, run `DEPS=<dir> scripts/setup.sh` once; `deps/env.sh` remembers it.

`setup.sh` fetches the Arm toolchain and the Pico SDK into `deps/`, downloads flicker-free Elite, and builds
`build-dual-boot/presto_dual_boot.uf2` (`--beeb`: `build/presto_beebjit.uf2`, `--master`:
`build-master/presto_master.uf2`). Flash it as in the [install steps](#install-on-a-presto), or run
`scripts/setup.sh --flash` with the Presto in BOOTSEL mode. To rebuild after a change:
`. deps/env.sh && scripts/build-dual-boot.sh` (one machine: `ninja -C build presto_beebjit` or
`ninja -C build-master`).

### What `setup.sh` downloads

Everything is fetched over HTTPS from these places; re-running keeps what's already there.

| What | From | To | When |
|---|---|---|---|
| Arm GNU toolchain 14.2 | [developer.arm.com](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) | `deps/` | always (unless your platform has no prebuilt one: then your own `arm-none-eabi-gcc`) |
| Pico SDK 2.2.0 and its submodules | [github.com/raspberrypi/pico-sdk](https://github.com/raspberrypi/pico-sdk) | `deps/pico-sdk` | always |
| `pioasm` and `picotool`, prebuilt | [github.com/raspberrypi/pico-sdk-tools](https://github.com/raspberrypi/pico-sdk-tools/releases) | `deps/` | Windows only (elsewhere the SDK builds them; it downloads picotool's source on first configure) |
| Flicker-free Elite for the Model B | [Mark Moxon's GitHub](https://github.com/markmoxon/elite-source-code-bbc-micro-disc/tree/flicker-free/5-compiled-game-discs) | `discs/elite-disc-flicker-free-sth.ssd` | always |
| Flicker-free Elite for the Master | [elite.bbcelite.com](https://elite.bbcelite.com/versions/flicker_free_elite/elite-master-flicker-free-sng47.ssd) | `discs/` | unless `--beeb` |
| Prince of Persia, Bitshifters demos (`bs-scr-beeb`, `bs-twisted`, `EvilIn11`) | [bitshifters.github.io](https://bitshifters.github.io/) | `discs/` | unless `--beeb` |
| Arcadians | [bbcmicro.co.uk](https://www.bbcmicro.co.uk/) | `discs/arcadians.ssd` | unless `--beeb` |
| Wobble Colours, Bar Beeb (Bitshifters) | [bitshifters.github.io](https://bitshifters.github.io/) | `discs/` | `--demos` |

### ROMs

These aren't part of this repository; supply your own. The build needs them in `roms/` (`--beeb` needs only the
Model B's three):

| File | ROM |
|---|---|
| `roms/os/os12.rom` | MOS 1.20 (Model B) |
| `roms/general/basic2.rom` | BBC BASIC II (Model B) |
| `roms/general/dfs12.rom` | DFS 1.20 (Model B) |
| `roms/mos3.20/` `mos.rom`, `dfs.rom`, `viewsht.rom`, `edit.rom`, `basic4.rom`, `adfs.rom`, `view.rom`, `terminal.rom` | MOS 3.20 (Master 128) |
| `roms/general/gxr.rom` | Graphics Extension ROM (optional, built in when present) |

Put them there before running `setup.sh`; without them it stops and lists what's missing. Files already there are kept. `--apt` installs
the host packages (CMake, Ninja, a host compiler) with `sudo apt`.

### Build options

One machine and one board per build; everything else is a switch:

| Option | |
|---|---|
| `-DMACHINE=beeb` | The BBC Model B on beebjit (the default): `build/presto_beebjit.uf2` |
| `-DMACHINE=master` | The BBC Master 128 on Kieran Connell's emulator: `build/presto_master.uf2`. `scripts/setup.sh --master` fetches its discs and builds it in `build-master/`; [docs/master/README.md](docs/master/README.md) has how it runs and why the Master isn't on beebjit |
| `-DBOARD=presto` | The board (the only one so far; [docs/porting-a-board.md](docs/porting-a-board.md)) |
| `-DSOUND=ON` | The BBC's sound on the Presto's piezo |
| `-DAMBIENT=ON` | The LEDs on the back lit with what's on screen |
| `-DAPP_SOURCES=...` | A program built in to run alongside the machine (`src/common/machine_hook.h`), with `-DAPP_INCLUDES`, `-DAPP_DEFINES` |
| `-DBEEB_DISC=<image>` | (Master) the disc built in; `-DPRESTO_BEEBJIT_DISC=<image>` for the Model B |

The first names still work: `-DPRESTO_MACHINE`, `-DPRESTO_BEEBJIT_SOUND`,
`-DPRESTO_BEEBJIT_AMBIENT`, `-DMACHINE_EXTRA_SOURCES` / `_INCLUDES` / `_DEFINES`.

```sh
. deps/env.sh
cmake -S . -B build-master -G Ninja -DMACHINE=master -DSOUND=ON && ninja -C build-master
```

### Source layout

| Directory | |
|---|---|
| `src/cores/beebjit/` | [beebjit](https://github.com/scarybeasts/beebjit), ported to the RP2350: the Thumb-2 JIT backend and memory and render changes, on upstream 2ff70a0 (listed in its `UPSTREAM`) |
| `src/cores/kc-beeb/` | Kieran Connell's Master 128 core, with a few small changes (its `UPSTREAM`) |
| `src/machines/beeb/`, `src/machines/master/` | Each machine's glue: a core on an RP2350; the Model B's harness tests |
| `src/common/` | Any RP2350 board: the command layer and the web page (`api/`), the USB channel, drive 0 and the save disc, the flash by region, the sound, the program hook, the board interface (`board.h`) |
| `src/boards/presto/` | The Presto: its panel, PSRAM, SD card, WiFi and web server, LEDs, flash layout |

[docs/cores.md](docs/cores.md) says which core does what on each machine, with the measured load.

## Tools

`tools/presto.py` speaks the firmware's command layer over USB: the same commands, by the same
names, as the web page's `/api/<name>`. `presto.py <name> [args]` gives the text reply,
`presto.py api <name> [args]` the JSON one (`presto.py api status`, as `GET /api/status`).

| Command | |
|---|---|
| `presto.py status` | The machine, board, speed, disc, saves, LEDs (as `/api/status`) |
| `presto.py restore` | The built-in disc as it came (what games saved to it forgotten) |
| `presto.py program` / `command <cmd>` | A program built in alongside the machine: its panel, a command |
| `presto.py audio` / `leds` | The sound's state (`-DSOUND`), the LEDs' (`-DAMBIENT`) |
| `presto.py shot out.png` | The framebuffer, read back as a PNG |
| `presto.py stats` | Per-core load and emulation speed |
| `presto.py raw turbo` | Run flat out |
| `presto.py raw lock` | Rows drawn after the panel's scan passed them |
| `presto.py key <sdl scancode> [ms]` | Press a BBC key |
| `presto.py state <snapshot.json>` | Load a BBC Micro Bot snapshot |
| `presto.py discs` / `disc <name>` / `put <file>` | The SD card's discs |
| `presto.py wifi secrets.py` / `net` | Save the WiFi network / show the link |
| `presto.py bootsel` | Reboot into the bootloader for flashing |

[AGENTS.md](AGENTS.md) has notes for developers and coding agents: how to
build and measure, where things are, and what hasn't been tried yet.

## Credits and licence

- **[beebjit](https://github.com/scarybeasts/beebjit):** Chris Evans.
- **[Graham Sanderson](https://github.com/kilograham/b-em/tree/pico):** the BBC Micro on the
  RP2040, which showed it could be done on a microcontroller at all.
- **[Kieran Connell](https://github.com/kieranhj):** for inspiring me to hack small devices again,
  and for the [BBC Master 128 emulator](https://github.com/kieranhj/esp32-beeb) in `src/cores/kc-beeb/` (GPL v3), the
  sound, the ambient LEDs, the Windows build and the disc-track cap.
- **[Andy Nightingale](https://github.com/andriodious):** the fix that lets the Presto save its WiFi
  details over USB ([#1](https://github.com/8bitkick/rp2350-bbc-micro/pull/1)).
- **ST7701 driver:** adapted from [Pimoroni's](https://github.com/pimoroni/presto) MIT-licensed driver.
- **[Flicker-free Elite](https://github.com/markmoxon/elite-source-code-bbc-micro-disc):** Mark
  Moxon. Elite is © Ian Bell and David Braben. `setup.sh` fetches it and builds it into the firmware;
  the source tree doesn't include it.
- **Screenshots:** Exile © Superior Software; Wobble Colours by Tom Seddon of [Bitshifters](https://bitshifters.github.io/).

beebjit is licensed under the GNU GPL v3, as is Kieran Connell's Master 128 emulator, and so is this port; see [COPYING](COPYING) and [LICENSE](LICENSE). The ROMs
aren't part of this repository; see [ROMs](#roms).

### Startup status

On power-on, the Presto shows an owl startup screen with build details, DHCP/IP
progress and optional Bluetooth joystick/keyboard status. Open `http://beeb.local/`
after boot. See [startup screen behaviour and testing](docs/startup-screen.md).

## Optional Bluetooth keyboard and Nimbus

Presto builds can enable an original SteelSeries Nimbus and a Classic Bluetooth HID
keyboard with `-DBLUETOOTH=ON`. The web interface then provides discovery,
connection/reconnection and separately saved per-machine controls and keyboard
mappings for both BBC Model B and Master. BLE-only keyboards and Nimbus+ are not
supported. Bluetooth is off by default.
See [Bluetooth setup, build and validation](docs/bluetooth.md).

### Touchscreen controls

Touch the running emulator to open its keyboard. Tap a key to press it and resume,
or choose **SETTINGS** for the SD file chooser, machine/sound/LED configuration,
and system status. BOOT opens the file chooser directly. Tap a filename to load
it; **PG-UP / PG-DOWN** page through longer lists. Bluetooth pairing and key/button
mapping can also be managed on the touchscreen, without a browser.

Keyboard and Nimbus navigation remain available. Emulation pauses and sound mutes
while a menu is open; web and Bluetooth stay responsive. See the [screen previews,
controls and build options](docs/startup-screen.md#touchscreen-and-boot-menus).


### BBC enhancements in the dual-boot build

The Model B uses adaptive sideways-bank dispatch and the VideoNuLA palette path in the dual-boot build. Classic BBC video continues to use the packed display path. For a standalone Model B build, enable these features with `-DBEEBJIT_ADAPTIVE_BANKS=ON -DPRESTO_NULA_DISPLAY_EXPERIMENT=ON`. DFS 1.20 is used with 64 KB of sideways RAM in banks 4–7.

Both machines write changes to eligible 40- and 80-track DFS SSD images loaded from the SD card. Allow the write to finish before powering off. The status API reports pending writes, errors and completed saves in `sd_save`. The writer verifies the original, writes and checks a temporary image, and keeps the previous version as a backup. Images uploaded over the web stay session-only.

The owl startup screen and touchscreen BOOT controls are inherited from PR #13. The Master borrows its renderer framebuffer for the menu so a resident plugin and the menu can share limited SRAM. Model B touchscreen keys wait for the emulated keyboard scan, up to ten frames. The Master holds a touchscreen key for five frames. Ordinary web key presses retain their three-frame timing.
