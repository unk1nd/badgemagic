# badgemagic

My contribution to the showcase: a demo-scene firmware and a scene, UnkinD, for the 11 x 44 LED name badge sold as
"magic badge" / "Badge Magic" (WCH CH582M chip).

![UnkinD](gfx/unkind2_preview.gif)

The badge draws everything itself, 76 pictures a second with 16 brightness levels per LED: a solid logo that turns, a
neon sign in a thunderstorm, Froste the cat, the flag of Norway, a longship, a heart, a bomb and 40C3 pressed into
metal. The scene is [gfx/unkind2.fx](gfx/unkind2.fx).

It is based on [xecaz/badge.magic.xecaz](https://github.com/xecaz/badge.magic.xecaz), which is a fork of
[FOSSASIA's Badge Magic firmware](https://github.com/fossasia/badgemagic-firmware) (Apache 2.0). Their full history is
in those repositories.

**Warning:** flashing replaces the badge's factory firmware for good (it is read-protected and cannot be saved
first). Board revisions differ in their LED pins and buttons; a wrong build can leave the display dark. You do
this at your own risk.

## What is different from xecaz's version

- **It works with a Mac.** macOS now recognises the badge over USB, scenes and firmware are sent with `--send usb`,
  and the firmware can be built in Docker (`tools/build-fw-docker.sh`).
- **More ways to draw.** Besides xecaz's effects, the engine has three new kinds of step in a scene script: `stage` (a
  picture in front of a moving background such as a storm, fire or a vortex), `story` (a picture that comes alive, such as
  a flag in the wind) and `act` (scenes drawn entirely by code, such as solid 3D shapes). There are also smaller ones:
  `land`, `erupt`, `snow`, `draw` and `walk`.
- **Its own shading.** The 16 brightness levels are the same as xecaz's, but the new effects shade with them
  differently: solid shapes are lit from one side, far parts are dimmer, backgrounds are pushed down and go dark right
  around the letters, and the levels are kept far apart for more contrast.
- **A charging screen.** Plugged in, the badge shows "Charging" or "Full" and a bar. Uploads work all the while.

## What is different from FOSSASIA's firmware

Most of this comes from xecaz's version.

- 16 brightness levels per LED (bit planes, 39 µs unit), display swept about 77 times a second.
- An effects engine (`fw/src/fx.c`): the badge plays a scene of up to 16 pictures and a list of steps, stored in
  its flash. The same C file is compiled on the PC to make previews.
- Firmware update over USB (`tools/fwupdate.py`, about 7 seconds), so the bootloader is only needed once.
- Bluetooth, the menu, the clock and the games are gone. WCH's Bluetooth library also held the scheduler, so
  there is a small one of our own (`fw/src/sched.c`). The image is 150 KB instead of about 200 KB.
- Charging screen (`fw/src/charge.h`): plugged in, the badge shows "Charging" or "Full" and a bar.
  USB uploads work all the while; a scene that was sent is shown at once, and KEY2 short goes from the charging screen
  to the scene and back.
- Keys: KEY1 short shows the speed ("FF MM": pictures in the last second, slowest picture in ms), KEY2 long
  switches off, KEY1 wakes.
- KEY1 works on both wirings of these boards: the key pulling its pin (PA1) to the supply, or to ground as on
  newer boards (FOSSASIA issue #213, where KEY1 did nothing). The firmware finds out by itself which one it is
  on; `tools/keyprobe.py` shows what it found. Tested on one badge of each kind: speed readout, off and wake.

## Folders

| Folder | Content |
|---|---|
| `fw/` | the firmware (build with `make`, see below) |
| `tools/fxscene.py` | scene script -> scene, preview on the PC, send to the badge |
| `tools/fwupdate.py` | sends a firmware image to a badge that already runs this firmware |
| `tools/build-fw.sh` | builds `fw/` inside a bubblewrap sandbox |
| `tools/build-fw-docker.sh` | the same build inside a Docker container, for macOS |
| `tools/badge.py` | sends classic 1-bit messages ("wang" protocol), for stock and FOSSASIA firmware |
| `tools/greystream.py`, `tools/logo_*.py` | older grey-level picture tools from before the engine |
| `tools/99-wch-isp.rules` | udev rule for access to the badge and the chip's bootloader |
| `gfx/` | scene scripts (`*.fx`), their pictures and some previews |

## Building

You need the MounRiver RISC-V GCC (`riscv-none-embed-`), which is not included. `tools/build-fw.sh` expects it
in `tools/toolchain/RISC-V_Embedded_GCC/` and builds for the board this was made on:

```
tools/build-fw.sh          # = make KEY_COUNT=2 LED_PIN_T_B6=1 ..., output in fw/build-xecaz/
```

On macOS use `tools/build-fw-docker.sh`, which does the same in a Docker container. It needs the Linux x86-64
toolchain in that folder, not the macOS one.

xecaz's board is printed `B1144C_250901` and mine `B1144C_260404`: both have two buttons, USB-C and LED line T
on PB6. Other boards need other settings (see `fw/README.md` and the Makefile). The same image also runs on badges
of this kind whose KEY1 is wired the other way round (pulling to ground).

## Getting it onto a badge

The first time, the image goes in through the chip's bootloader with
[wchisp](https://github.com/ch32-rs/wchisp): `wchisp flash fw/build-xecaz/badgemagic-ch582.bin`. On this board
the bootloader starts when KEY2 (next to the USB socket) is held while capacitor C3 is shorted for a moment;
it stays for about 10 seconds. Do not run `wchisp config reset`; it is not needed.

After that, updates go over USB:

```
python3 tools/fwupdate.py --send /dev/hidrawN
python3 tools/fwupdate.py --send usb             # on macOS
```

## Scenes

```
python3 tools/fxscene.py gfx/unkind2.fx                        # check, show the size
python3 tools/fxscene.py gfx/unkind2.fx --preview out.gif      # draw it on the PC with the engine's own code
python3 tools/fxscene.py gfx/unkind2.fx --send /dev/hidrawN    # store it on the badge
python3 tools/fxscene.py gfx/unkind2.fx --send usb             # the same on macOS
```

A scene script is a few lines of text:

```
rate 76
image logo xecaz_still.png
text  line Hello from the badge!

show     logo 2000
zoom     logo 3000 from=0.034 to=9 turns=1 twin=1 gain=0.6
plasma   7000 over=line scroll=1 wait=800 tail=700
wormhole 3000 squares=12 depth=22 curve=3
cubes    4000 count=4 size=2.6 bounces=4
```

All words and options are listed at the top of `tools/fxscene.py`; the step format is in `fw/src/fx.h`.
A scene may take up to 16,376 bytes. Previews need `gcc` and Python with Pillow.

![cubes](gfx/cubes_preview.gif) ![wormhole](gfx/wormhole_preview.gif) ![twin](gfx/twin_preview.gif)

## Licence

Apache License 2.0, as the firmware it is based on (`fw/LICENSE.md`). The font in `tools/font.json` comes from
FOSSASIA's Badge Magic app. WCH's libraries under `fw/CH5xx_ble_firmware_library/` carry their own terms.
