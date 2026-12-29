# Sega Rally Championship (arcade, 1995) for Nintendo Switch 2, with Vulkan

Patches and scripts to build [sega-rally-recomp](https://github.com/LaurentGarcia/sega-rally-recomp),
the static recompilation of the Model 2A arcade game, as Switch 2 homebrew for kaiHEN.
The game runs as native code and its 3D is drawn by the GPU through Vulkan.

This repository **contains no ROMs, game data or binaries**. You need your own ROMs of
**Revision B** (`srallycb` in MAME). The files you build contain the game: **do not share them**.

## State

Version 0.4, built and tested on a real console: speed, sound, 16:9 and vibration all work.
It holds a steady 57.5 frames a second, the arcade board's own speed (measured with 0.3, over almost four minutes).
In 16:9 scenery may pop in at the sides, since the game was made for a 4:3 screen.

## What it adds

- Three CPU cores: game, sound board and picture each on their own
- Faster memory, timing and event handling than the original project, with the same results in our tests
- 3D at up to four times the arcade's resolution (2046x1152 by default in 16:9)
- 16:9 that shows more of the track instead of stretching it
- Controller vibration: jumps, walls, other cars, gear changes, steering wheel jerks and the ground
- Optional CRT effect; arcade settings and records are saved

## Building (Linux or WSL, with git and Docker)

Check your ROMs first. If all is well this writes `srally_revb.zip` in the current folder:

    python3 check_rom.py /folder/with/your/zips

Then build:

    bash build.sh /path/to/srally_revb.zip

If Docker requires root: `sudo bash build.sh ...`. Have at least 5 GB free.
To give the program an icon, put a 256x256 `icon.jpg` next to `build.sh`.

## SD card

Copy the folder `out/segarally-vk` into `/switch/`, then launch from hbmenu:

    /switch/segarally-vk/segarally-vk.nro
    /switch/segarally-vk/assets/

## Controls

| Button | Action |
|---|---|
| Left stick, left / right arrows | steer |
| ZR or A | accelerate |
| ZL or B | brake |
| R / L (or right stick up / down) | gear up / down |
| X | view |
| Y | handbrake |
| - | coin |
| + | start |
| Up arrow | 16:9 / original format |
| Down arrow | how the sky fills the sides (16:9 only) |
| Left stick click | CRT effect |
| Right stick click | test menu |
| + and - together for 1 second | save and leave |

## Optional files in /switch/segarally-vk/

| File | Effect |
|---|---|
| `scale.txt` | internal resolution, a number from 1 to 4 (normally 3) |
| `volume.txt` | volume, from 1 to 20 (normally 6) |
| `vibra.txt` | vibration strength, from 0 (off) to 10 (normally 6) |
| `4-3.txt` (empty) | start in the original format |
| `crt.txt` (empty) | start with the CRT effect |
| `onecore.txt` (empty) | everything on one core, to compare |
| `nosound.txt` (empty) | no sound, to compare speed |

The log is `log.txt`; saves are in `save/`.

## Warning

Using a modified console can get you banned online, and homebrew can damage it.
Use at your own risk, with no warranty. This is an unofficial project, not affiliated with or endorsed by
SEGA or Nintendo. Sega Rally Championship, its code, art, music and names belong to SEGA.

## Thanks

- **SEGA** and the original team, for Sega Rally Championship
- [LaurentGarcia](https://github.com/LaurentGarcia/sega-rally-recomp): sega-rally-recomp, which all of this is built on
- [alphanu1](https://github.com/alphanu1/daytona-arcade-recomp) (Ben Templeman) and contributors: daytona-arcade-recomp, where that project started
- [MAME](https://github.com/mamedev/mame) and its developers: years of work on the Model 2 hardware
- [antonioneves69](https://github.com/antonioneves69/Supermodel), [njz3](https://github.com/njz3/Supermodel) and the
  [Supermodel](https://github.com/trzy/Supermodel) team, and [biggestsonicfan](https://github.com/biggestsonicfan/m2-hle2):
  their notes on the game's memory and steering motor made the vibration possible (no code was copied)
- [ouncebrew](https://github.com/ouncebrew): kaiHEN, libounce, ounce-devkit, OunceVK
- [devkitPro](https://devkitpro.org) and [switchbrew](https://github.com/switchbrew/libnx): devkitA64 and libnx
- [Mesa](https://mesa3d.org): NVK, and lavapipe for testing
- **Claude** (Anthropic): wrote the Switch 2 adaptation, the speed-ups and the scripts;
  building and console testing were done by the repository author

## License

BSD-3-Clause (see `LICENSE`), same as sega-rally-recomp. It does not cover SEGA's game or anything made from its ROMs.
