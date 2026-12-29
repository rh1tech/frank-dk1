<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# frank-dk1

Dungeon Keeper (Bullfrog, 1997) for the FRANK RP2350 boards: KeeperFX 1.4.0,
the open-source remake of the game's code, on a single RP2350 with 8 MB of
PSRAM. The menus at 640×480, the game at 320×200, on HDMI; the sound effects,
the speech, the CD's music and the intro film; a USB keyboard and mouse; the
game's files on the microSD card. Built on
[frank-sdk](https://github.com/rh1tech/frank-sdk).

| Board | `BOARD` | Tested |
|---|---|---|
| FRANK M2 (Murmulator 2.0) | `M2` | yes |
| FRANK Nano | `FN` | yes |
| FRANK Zero | `FZ` | built, not run |
| FRANK Next rev A, rev B (the master) | `NA`, `NB` | built, not run |
| Olimex RP2350pc | `OL` | built, not run |
| Waveshare RP2350-PiZero | `Z0` | yes |

The images are on the
[releases page](https://github.com/rh1tech/frank-dk1/releases):
`<board>_frank-dk1_2_00.uf2`. The keyboard and mouse go on the native USB
port (its console on the UART), on the FRANK Nano and FRANK Zero on the
PIO-USB port (the console on the native USB), on the PiZero on either port.

![Welcome screen](screenshots/welcome.png)
![Main menu](screenshots/main_menu.png)
![The campaign map](screenshots/campaign_map.png)
![Loading a level](screenshots/loading.png)
![The first level](screenshots/level.png)
![First person: an imp's eyes](screenshots/first_person.png)
![Paused (F12)](screenshots/paused.png)
![Settings](screenshots/settings.png)

The frames as the board sends them over HDMI (the M2, a USB capture stick).

| | |
|---|---|
| CPU | RP2350B at 504 MHz (1.65 V), or 378 MHz in Settings; both cores draw |
| Memory | 520 KB SRAM, 8 MB PSRAM (168 MHz), 16 MB flash (126 MHz) |
| Video | 640×480@60 HDMI (HSTX): the menus 640×480, the game 320×200 doubled |
| Sound | 44.1 kHz stereo over HDMI (or the board's I2S DAC): effects and speech, the CD's music, the films' sound |
| Input | USB keyboard and mouse (a gamepad works in the firmware's menus) |
| Data | a KeeperFX 1.4.0 installation with your Dungeon Keeper CD's files, in `/keeper` on the card |

Measured on the M2 in the first level: 60 frames a second, in step with the
display, in the dungeon and in first person; 49 with the view zoomed all the
way out; 53 at 378 MHz. The game's logic runs at its full 20 turns a second.
A level loads in about 10 seconds, the game in about 11.

The pointer is laid over the picture as it is sent out, not drawn into the
game's frame: it follows the mouse at every display frame, also where the
menus draw fewer pictures than that.

## Installing

1. **The game's files.** Copy a KeeperFX 1.4.0 installation (`keeperfx.cfg`,
   `fxdata/`, `campgns/`, ...) to `/keeper` on the card, and your Dungeon
   Keeper CD's (or GOG's) files beside it: `DATA`, `LDATA`, `LEVELS`, `SOUND`.
   The welcome screen checks for them and says which file is missing.
2. **The sound,** converted once on a computer (Python 3, nothing else; about
   10 s):

   ```
   tools/convert_sound.py /Volumes/FRANK/keeper
   ```

   It writes `sound/sound.fdk` (about 7 MB) and `sound/speech_*.fdk`: 4-bit
   ADPCM at 11025 Hz, which the board copies into its flash on first use and
   plays from there. Without them the game is silent.
3. **The music,** from an image of your CD (Nero `.nrg`, or a `.cue` with its
   `.bin`; about a minute):

   ```
   tools/extract_music.py "Dungeon Keeper.nrg" /Volumes/FRANK/keeper
   ```

   It writes `music/keeper02.fdm` .. `keeper07.fdm` (36 MB): the CD's audio
   tracks as 22050 Hz stereo ADPCM, streamed from the card while the game
   plays.
4. **Flash** your board's UF2 (the releases page): hold BOOTSEL, plug in,
   copy the UF2 to the drive.

With the card in the board, `tools/put.py FILE... DEST` copies files onto it
over the USB console (the dev builds) at about 550 KB/s.

`/keeper/args.txt` holds KeeperFX's command line, one line (`-nointro`, or
`-level 1` to start in a level). The intro film plays at each start; any key
or mouse button skips it.

**The menu** (F12, or Home on a gamepad; in the menus or in a level): back to
the game, Settings, Restart (asked twice). In Settings:

- *Picture*: scan lines, an FPS counter.
- *Sound*: the output (the board's DAC, a HAT or PWM with the picture as plain
  DVI, which every monitor shows, or HDMI; the board's speaker or headphones
  where it has them), the music's and the sounds' volume.
- *Mouse*: its speed, its up and down.
- *System*: the CPU's clock (504 or 378 MHz), the PSRAM's and the flash's, the
  welcome screen on or off.

New clocks start with the next boot. If the board does not come up with them,
it returns to the safe ones (504 / 66 / 66 MHz) by itself. Del held at
power-on brings back DVI, the board's own sound output and the default clocks.
The settings are in `/frank-dk1.ini` on the card, the volumes in the game's
own settings.

**The USB port.** The M2's port powers devices poorly: a 2.4 GHz mouse
receiver behind a keyboard's hub dropped off the bus. If a device misbehaves,
a self-powered USB hub between the board and it helps.

## Building

Pico SDK 2.2 (`~/pico/pico-sdk` or `PICO_SDK_PATH`), the Arm GNU toolchain 14,
CMake, Ninja, Python 3.

```
./build.sh M2          # dev build: the console on the native USB (CDC); build-m2/
./build.sh M2 -hid     # the native USB hosts a keyboard and mouse, no console; build-m2-hid/
./build.sh M2 -uart    # the console on the UART
tools/b.sh M2          # the dev build, quietly: errors and memory use only
./flash.sh M2 [image]  # ~BOOT~ over the console, then picotool
```

`-DFRANK_CONSOLE=uart -DFRANK_USB_HOST=native` (configured by hand) gives a
keyboard-and-mouse build with its console on UART0 (GPIO0/1): the bench's
debug probe reads it, and `~BOOT~` still works. On the M2 those pins are the
PS/2 mouse's, which is off in that build.

## How it works

- **The engine** is KeeperFX v1.4.0 (`keeperfx/`), every change marked
  `frank-dk1:` inside `#ifdef FRANK_DK1` and listed in MODIFICATIONS.md
  (`tools/check-mods.sh`). Its limits go back to Dungeon Keeper's own (85×85
  maps, 2048+512 things, 256 creatures, DK's view distance, config tables at
  about twice what the game defines): the game state is 3.8 MB instead of
  KeeperFX's 51 MB. Single player only: no network play, no Lua (only mods
  and custom maps use it).
- **Speed.** The view is triangles with 32×32 textures. They go into a queue
  that both cores draw, each its own rows, in assembly; the textures in use are
  kept in SRAM (`src/port/kfx_gpoly.c`), as are the view's geometry and the
  list of what is where in depth. The picture is the engine's own to the pixel
  (`tools/gpoly_test.sh` compares hundreds of thousands of triangles).
- **Memory.** The engine's data in PSRAM (6 MB static, the rest heap), the
  rasterisers and the view renderer in SRAM. The level's textures, the sound
  banks and the converted sound live in a mirror in the flash
  (`src/port/kfx_flash.c`), read in place; the creature sprites (13 MB) go
  through a bounded LRU cache (`src/port/kfx_sprcache.c`). Core 0's stack has
  a hardware limit (MSPLIM): an overflow faults with its function named in
  the crash report instead of overwriting the heap.
- **Video** (`src/port/kfx_video.c`, `fsdl2.c`). Core 1 turns each line of
  the 8-bit frame into HDMI pixels through the palette. The game's 320×200
  frame is drawn and shown from SRAM; the menus' 640×480 is drawn in PSRAM
  and shown in two halves: its even rows from SRAM, its odd rows from PSRAM,
  read ahead of the beam by core 1's main loop (a DMA from PSRAM stalled the
  HDMI's own DMA; the XIP stream engine starved behind core 0).
- **Sound** (`src/port/kfx_sound.c`). 32 voices of ADPCM from the flash, the
  CD music streamed from the card, the films' sound, all mixed on core 1 at
  44.1 kHz into frank-sdk's audio ring (HDMI or I2S).
- **The films** (`src/port/kfx_movie.cpp`): the CD's Smacker files decoded as
  they are read from the card (libsmackerdec), their Huffman tables (1.8 MB
  for the intro) in a part of the game state unused outside a level.
- **The firmware's own screens** (`src/ui/`, `src/port/kfx_ui.c`): the welcome
  screen, whose picture `tools/mkscene.py` renders, the settings, the paused
  menu and the errors; they use the renderer's memory while the game waits
  (`kfx_pool.h`). `tools/host_render.sh` draws them on a computer. The progress
  bars over loading and flash copies: `kfx_progress.c`. The clocks and the
  settings' file: `kfx_cfg.c`.
- **USB** (frank-sdk): a mouse is read by its report descriptor (16-bit axes,
  report IDs, more buttons; `drivers/input/usbhid/hid_mouse.c`), and a hung
  enumeration restarts the USB host instead of leaving the mouse dead.

## Development and testing

The dev build's console (`~C help~` lists its commands) reports the heaps,
the frame rate, the sound, the USB devices and more; `tools/play.py SCRIPT`
plays a test script through it (keys, mouse moves and clicks, waits on the
game's state, HDMI frames and sound measured by the bench's capture stick):
`tools/scripts/repro_line.txt` goes from the main menu to the first level,
`tools/scripts/screenshots.txt` took the pictures above.

```
tools/scan.py          # compile every engine source for the board, no link
tools/sizes.py [STRUCT] # the engine's structs' sizes on the board
tools/check-mods.sh    # the marking of keeperfx/ against v1.4.0, MODIFICATIONS.md
tools/prof.py LOG      # a "prof" sample dump as a table of functions
```

## Not yet

- The FRANK Zero, the FRANK Next and the Olimex run (built, not run yet).
- A mod's own music and speech (OGG/MP3 files); multiplayer.

## Credits

- **Dungeon Keeper** © 1997 Bullfrog Productions / Electronic Arts. Dungeon
  Keeper is a trademark of Electronic Arts. No game data is included: you
  need your own copy.
- **KeeperFX** by the KeeperFX team (github.com/dkfans/keeperfx), GPL-2.0:
  the game's code, rewritten.
- **libsmackerdec** by Barry Duncan, after FFmpeg's Smacker decoder by
  Konstantin Shishkov, LGPL-2.1+ (via devilutionX and frank-diablo): the
  films.
- **centijson** by Martin Mitáš, MIT: the TOML and JSON configs.
- **miniz** by Rich Geldreich, RAD Game Tools and Valve Software, MIT: zip.
- **IM Fell English SC** by Igino Marini (the logo) and **Inter** by Rasmus
  Andersson (the text), SIL OFL 1.1 (fonts/).
- **frank-sdk** (github.com/rh1tech/frank-sdk): the boards, video, sound,
  input, storage; with the Raspberry Pi Pico SDK (BSD-3-Clause), TinyUSB
  (MIT), FatFs (ChaN).
- **frank-dk1** © 2026 Mikhail Matveev.

## Licence

GPL-2.0-or-later (LICENSE). KeeperFX is GPL-2.0 (keeperfx/LICENSE); centijson
and miniz are MIT, libsmackerdec LGPL-2.1+ (third_party/).
