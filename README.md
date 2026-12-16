# MX Bike for the Amiga

An Amiga port of MX Bike, the side-view dirt bike physics game (Windows: [slemmo/mxbikewin](https://github.com/slemmo/mxbikewin), Mac: [slemmo/mxbikemac](https://github.com/slemmo/mxbikemac)).

**Status: playable.** Main menu, the six built-in tracks and four built-in bikes, riders, races with countdown, laps and a top ten per track, Classic and Modern physics, the bike builder and the track editor. Ghosts are not ported yet, and there is one engine sound.

![MX Bike on an AGA Amiga](docs/amiga.png)

## What it needs
* A **68040 with an FPU** (68060 also works), the **AGA** chipset (A1200 or A4000) and Kickstart 3.0 or newer.
* About 300 KB of chip RAM and 300 KB of other RAM. Fast RAM helps.

## Run it
1. Get `MXBike.adf` from the latest run of the **Amiga build** workflow under the repo's *Actions* tab, or build it (see below).
2. In WinUAE or FS-UAE, boot your Workbench, insert `MXBike.adf` in DF0: and double-click **MX Bike** on the disk. No installing.
   You can also boot straight from the disk, or copy the `MXBike` program and its `tracks` drawer anywhere on your hard drive.
3. **Quit** in the main menu (or **Q**) goes back to Workbench.

### Suggested WinUAE setup
* **Quickstart:** A1200, then on **CPU and FPU**: 68040, FPU 68040 (or "CPU internal"), 32-bit addressing.
* **CPU speed:** turn the **JIT off** when you judge speed. With the JIT on, the emulated 040 is many times faster than a real one, so the frame rate tells you nothing about real hardware.
* **RAM:** 2 MB chip, 8–64 MB Z3 fast (needs 32-bit addressing).
* **Kickstart:** 3.1 or newer. (It was tested in FS-UAE with its free AROS Kickstart replacement.)

Press **F1** in the game to show how many milliseconds physics, drawing and the screen conversion take per frame. Those numbers tell us where to optimise.

## How to ride
Same controls as the Win/Mac versions:

| Control | Action |
|---|---|
| Pointer **height** (high = gas, low = brake) | Throttle and brake |
| **Up / W** and **Down / S** | Keyboard throttle and brake (switches automatically) |
| **Right / D** and **Left / A** | Lean forward / lean back |
| **T** | Automatic ↔ manual gearbox |
| **E / .** and **Q / ,** (manual) | Shift up / down |
| **R** | Restart · **Esc** or **P** pause · **F1** timings |

After a crash the rider gets back on after a moment.

## How it works
* **Same physics as Win/Mac.** `src/physics.c` is a line-by-line C port of `physics.rs`, in floating point on the 68040's FPU. The 040 has no hardware sin, cos, atan or exp, so `src/mathf.h` has polynomial versions instead of the slow software traps. `make test` runs the Win/Mac robot-rider test. On the six built-in tracks the C port's times are within about 2 seconds of the Rust original (Meadow Loop is 57.5 s in both).
* **Software rendering.** Each frame is drawn into an 8-bit chunky buffer in fast RAM (`src/render.c`, a port of `render.rs` at 320×256), converted to 8 bitplanes (`src/c2p.c`) and shown with the game's own copper list: lores PAL, 256 colours from a 24-bit palette, 64-bit fetch mode, double buffered. The display is borrowed from the OS and given back on exit.
* **Engine sound.** The Win/Mac versions synthesize engine sound at 44.1 kHz at startup. That's too slow for a 68040, so `tools/engine_sound` (the same synthesizer, copied from `audio.rs`) renders 14 short loops at 14 kHz, 8-bit, ahead of time into `src/engine_data.c`. In the game, Paula plays the loop nearest the engine's rpm and changes its pitch with the period register. On-throttle and off-throttle loops cross-fade with the throttle.
* **Game files** are the same JSON files the Win/Mac versions use. The built-in tracks are in `tracks/` next to the program. What you save goes to `data/` next to it: `data/tracks`, `data/bikes`, `data/riders`, `data/scores` (top tens) and `data/settings.json`. To bring tracks, bikes and riders over from Windows or a Mac, copy the files from their game files folder into the matching `data/` drawers. Top-ten files have the same names on all three, so they carry over too.
* **Menus and editors** (`src/app.c`, `src/builder.c`, `src/editor.c`, `src/ui.c`) are drawn into the same chunky buffer with the ROM's topaz font and a software mouse pointer. They are plain C, so `make ui-test` runs them on a PC with a scripted mouse and keyboard and saves screenshots to `build/shots`.

## Bike builder and track editor
* **Bike Builder** (main menu): every setting of the Win/Mac builder on four tabs, a live preview that settles on its suspension, *Drop test*, *Test ride* on the current track, and *Save* under a new name.
* **Track Editor** (main menu): starts from the current track. Press on the ground and drag to draw it (the red pen follows the pointer); press above or below it and drag to scroll; right-drag pans; Shift-drag moves the whole track. **+/-** zoom, the arrow keys pan, **Ctrl-Z** or **U** undoes. *Info* sets the name, description, length, laps, looping and getting back on after a crash. The strip at the bottom shows the whole track: click it to jump. *Test* rides it, *Save* puts it in `data/tracks`.

## Build it
The Amiga compiler is [bebbo's amiga-gcc](https://github.com/bebbo/amiga-gcc). The easiest way to get it is the `amigadev/crosstools` Docker image:

```sh
make docker      # builds build/MXBike with Docker
make             # or, with m68k-amigaos-gcc on your PATH
make adf         # build/MXBike.adf (pip install amitools for xdftool)
make test        # physics tests on your own computer (any C compiler)
make ui-test     # run the menus, builder and editor on your computer with a script
make preview     # render one frame on your computer to build/preview.ppm
make docker SUBSTEPS=4   # half the physics work, if a real 040 is too slow
```

To change the engine sound, edit `tools/engine_sound` and run `cargo run --release` in that folder. It rewrites `src/engine_data.c`.

## Licence
Like the Win/Mac versions: the code is **GPL-3.0-or-later** ([LICENSE](LICENSE)), and the art, sounds and tracks are **CC BY 4.0** ([LICENSE-ASSETS.md](LICENSE-ASSETS.md)).
