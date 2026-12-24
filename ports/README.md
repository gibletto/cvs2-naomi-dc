# Ports

Capcom vs. SNK 2 on PC (Windows and Linux), Nintendo 3DS, PSP and MiSTer. The ports play the NAOMI arcade game from
either of its GD-ROMs (the Japanese GDL-0007A, *Millionaire Fighting 2001*, and the American GDL-0008, *Mark of the
Millennium 2001*) and the Japanese Dreamcast version.

It's not an emulator. The decompiled game in the rest of this repository is compiled for each machine, and the port
does the job of the arcade board, the Dreamcast and Sega's libraries around it. A lot of that started out as the
Marvel vs. Capcom 2 ports' code.

To play on Windows, unzip a release, put the game's data in `roms/cvs2` and `disc` next to `cvs2.exe`, and run it.
`PLAYING.md` has the keys and settings. Linux works the same way, with the `.AppImage`. The other machines have their
own guides: [3DS.md](3DS.md), [PSP.md](PSP.md) (Dreamcast version only) and [MISTER.md](MISTER.md).
[NETPLAY.md](NETPLAY.md) shows how to play online, with pictures.
[OSC.md](OSC.md) covers sending the fight's state out to scoreboards and lights (PC, Linux and MiSTer).

**No game data is included.** You need at least one of these:

- The arcade, either disc or both: MAME's `cvs2mf` set (GDL-0007A, Japan) or `cvs2` set (GDL-0008, the US disc) in
  `roms/cvs2`. That's the CHD, `gdl-0007a.chd` or `gdl-0008.chd`, plus `cvs2gd.zip` (or `cvs2.zip`) for its PIC,
  which is the same for both. An already decrypted `SNKGD_SL.BIN` (`SNKGD_SL_0008.BIN` for the US disc) works too.
- The Dreamcast: your own Japanese disc (T-1249M) in `disc`, in any of these forms.

| What                                   | Example                                                 |
|----------------------------------------|---------------------------------------------------------|
| a CHD                                  | `Capcom vs. SNK 2 (Japan).chd`                          |
| a GDI with its tracks                  | `disc.gdi`, `track01.bin`, `track02.raw`, `track03.bin` |
| a CUE with its BINs (Redump's set)     | `Capcom vs. SNK 2 (Japan).cue` and its three `.bin`s    |
| track 3 alone, raw or as an ISO        | `Capcom vs. SNK 2 (Japan) (Track 3).bin`, `cvs2.iso`    |
| the files already extracted            | `1ST_READ.BIN` and the rest                             |

The first start decrypts an arcade CHD into `SNKGD_SL.BIN` next to it, so later loads are quick. A Dreamcast image
is read where it is, except a CHD, which the PC and PSP unpack once. The 3DS unpacks any image into `disc` on its
first start. The MiSTer reads a CHD where it is, and once the game is running it unpacks the disc into memory in the
background, so loads don't stutter. On the PC, Linux and the MiSTer the disc's files are read ahead into memory as
the game starts. `CVS2_DC_HOLD=0` turns that off.

The Dreamcast version can play in English with Derek Pascarella's translation patch (release 1.2), from your own
`.dcp`. The port patches the disc's files once and keeps the result next to the disc. None of the patch is in this
repository.

The Dreamcast's network menus work, but with no server to call, dialling up ends at the game's own "couldn't
connect" message. The Neo Geo Pocket link and the disc's web browser aren't there.

## How it fits together

- `CMakeLists.txt` compiles the decompilation's C, unchanged, four times: the arcade game, its test program, the US
  disc's game (not on the PSP) and the Dreamcast program. Each one becomes a single object with one global name, so
  all four link into one executable. `port/include/port_prefix.h` stands in for the Hitachi compiler's built-ins.
- `port/tools/gen_host.py` finds what a program uses that nothing defines, and fills the gaps: its data, buffers, and
  a stub for each library routine the port doesn't have yet, which says so in the log.
- `port/naomi/` is the arcade board. It puts main RAM at its arcade address, reads and decrypts the GD-ROM as the game
  asks (`naomi_gd.c`), handles interrupts and has Sega's NAOMI library routines. The test button switches between the
  game and its test program. `naomi_state.c` saves and loads the game's state, which netplay uses.
- `port/dc/` is what the Dreamcast adds: its program, the disc from a folder or an image (`dc_image.c`), the memory
  card, the music decoder and the English patch (`dc_eng.c`). The modem and serial port are there but switched off.
- `port/snd/` is the sound: an emulated sound CPU running the game's own driver, with Sega's sound library on top.
  The 3DS, PSP and MiSTer use `snd_drv.c` instead, the same driver rewritten in C, which is faster but can play a
  sound a hair early.
- `port/render/` has the renderers: the GPU one (`rd_gpu.c`), OpenGL (`rd_gl1.c`, used on the MiSTer and as the
  PC's fallback) and software (`rd_soft.c`).
- `port/sdl/` is the PC front end (`start.c` picks the version from the data it finds). `port/ctr/` is the 3DS's,
  `port/psp/` the PSP's and `port/mister/` the MiSTer's.
- `port/sys/` runs the game as a coroutine and makes a division by zero give 0, like the original compiler's code did.
- `port/net/` is netplay ([NETPLAY.md](NETPLAY.md)): rollback or delay-based, between the PC, Linux and the MiSTer.
  `port/relay/` is the relay a host can go through.

## PC (Windows, MSYS2 mingw32)

It's 32-bit, because the game keeps addresses in 32 bits. You need `mingw-w64-i686-gcc`, `-cmake`, `-ninja`,
Python 3 and SDL3. For SDL3, use MSYS2's `mingw-w64-i686-sdl3` if it still has one, or else the `i686-w64-mingw32`
folder from libsdl's `SDL3-devel-VERSION-mingw.tar.gz`, passed as `-DCMAKE_PREFIX_PATH=FOLDER`. From this folder:

    cmake -G Ninja -B build -DCMAKE_C_COMPILER=gcc
    ninja -C build
    build/cvs2 [--arcade | --dc] [FOLDER]

The game's C and its symbol tables come from the decompilation in the folder above. `build/cvs2dc` is the Dreamcast
version on its own. `cmake --install build --prefix FOLDER` makes a folder to play from, with the executables, the
DLLs and `PLAYING.md` (from `port/dist`).

Build options:

- `-DCVS2_DECOMP=FOLDER`: use a checkout of the decompilation somewhere else
- `-DCVS2_DC=OFF`: build only the arcade version
- `-DCVS2_US=OFF`: leave out the US disc's game
- `-DCVS2_SDL3=OFF`: build with SDL2 (`mingw-w64-i686-SDL2`), which only draws in software, with black borders

The game writes `cvs2.cfg` on its first start, with every setting in it commented out at its default. When you
upgrade, it adds any new settings to your file and leaves your own lines alone. The list lives in `settings[]` in
`port/sdl/start.c`.

Both versions run at the Dreamcast's speed by default (59.94 frames a second), whatever your monitor's refresh rate.
A timer paces the game, and vsync only lines each frame up with a refresh. If vsync would hold the game back, it's
turned off and the log says so.

The picture is drawn on the GPU through SDL_GPU (Direct3D 12 or Vulkan) at the biggest whole multiple of 640 by 480
that fits the window, with CvS2's background and diamonds in the borders. Whole multiples keep every pixel of the
game's art the same size. If SDL_GPU can't start, the game falls back to OpenGL (without `aa` or the sprite and HUD
modes), and then to software at 640 by 480.

Settings in `cvs2.cfg`:

- `rate = dc`, `arcade`, `arcade15` or a number from 57 to 61: the game's speed. `arcade` is the arcade board's
  slightly slower speed at 31 kHz, and `arcade15` its speed at 15 kHz.
- `dc_rate`: the same, for the Dreamcast version only. Without it, both versions run at `rate`.
- `vsync = on` or `off`: decide vsync yourself
- `scale`, `pillars`, `resolution`, `aa`, `sprites` and `hud`: the picture (`PLAYING.md` covers each one)
- `renderer = gl` or `soft`: use OpenGL or software drawing

Test runs show no message boxes, draw in software unless `cvs2.cfg` names a renderer, and run as fast as they can.
They play the arcade version unless you pass `--dc`, and keep the arcade's `eeprom.bin` and `backup.bin` in the
current folder. The test switches:

- `CVS2_FPS=n`: run at n frames a second; 0 runs as fast as it can
- `CVS2_FRAMES=n`: stop after n frames
- `CVS2_SHOT=n,m,...`: save those frames as `shot_n.bmp`, at 640 by 480 (`CVS2_SHOT_SCREEN=1` saves the whole
  window, borders and all)
- `CVS2_PRESS=n:key,...`: player 1 presses `start`, `up`, `down`, `left`, `right` or `b1` to `b6` at frame n;
  `coin`, `service`, `test` and `switch` put a coin in, press those buttons or switch versions
- `CVS2_VMU=FILE`: use this memory card (a missing file is a blank card); otherwise test runs have none
- `CVS2_FREEPLAY`, `CVS2_UNLOCK` and `CVS2_SNDLIMIT` (0 or 1) and `CVS2_COUNTRY` (`auto`, `usa` or `japan`): in
  test runs these count instead of `freeplay =`, `unlock =`, `sound_limit =` and `country =` (on every host)
- `CVS2_MATCH` (`ratio`, `3on3` or `single`) and `CVS2_BOSS` (0 or 1): the same for `match_type =` and `boss_rush =`
- `CVS2_CLOCK=seconds`: fix the clock (UTC)
- `CVS2_WAV=FILE`: record the sound

### Controls

The keyboard:

|                     | Player 1 | Player 2 |
|---------------------|----------|----------|
| move                | arrows   | I J K L  |
| punch (L, M, H)     | A S D    | R T Y    |
| kick (L, M, H)      | Z X C    | F G H    |
| start               | 1        | 2        |
| coin                | 5        |          |

The first controller plugged in is player 1's and the second is player 2's. Buttons are named by their position,
with the Xbox letter after:

| Button                 |                      |
|------------------------|----------------------|
| d-pad, left stick      | move                 |
| West (X), North (Y)    | light, medium punch  |
| left or right shoulder | heavy punch          |
| South (A), East (B)    | light, medium kick   |
| left or right trigger  | heavy kick           |
| Start                  | start                |
| Back                   | coin                 |

So an arcade stick's top row punches and its bottom row kicks, like on the cabinet. On the Dreamcast those six
buttons are its X Y L A B R. A `gamecontrollerdb.txt` next to the executable adds controllers SDL doesn't know.

| Key                          |                                                                   |
|------------------------------|-------------------------------------------------------------------|
| F1, or Back + right shoulder | the menu, controls, settings and netplay, over the paused game     |
| F2                           | the arcade's test button, which opens its test program            |
| 9                            | the arcade's service button                                       |
| F3                           | game and drawing time per frame, and the frame rate               |
| F4                           | custom colours: everyone's, only yours, or none                   |
| F9                           | switch to the other version                                       |
| F10                          | scaling: `integer` (whole multiples), `fit` (4:3) or `stretch`    |
| F11, Alt+Enter               | full screen, `desktop` or `exclusive` (F1's FULL SCREEN)          |
| Escape                       | quit                                                              |

The F1 menu has five tabs; Tab or a shoulder button changes the tab, and Shift+Tab goes back. The mouse works too. On
CONTROLS, Enter sets that control and then each one below it from the keys or buttons you press in turn (F2 or holding
Back skips one, Escape or holding Start finishes), Delete puts its default back, and Escape closes the menu. SETTINGS has
the menus' language (F5 and the button at the top right change it too), the arcade's free play, unlock bosses, boss rush, the arcade's match type,
the Dreamcast's language, the arcade disc, the test program and a restart. DISPLAY has the renderer, the picture,
scaling and full screen, and the game's speed, vsync and VRR, all taking effect at once. SOUND has the volume, the
output and its mode. NETPLAY hosts or joins a game. `cvs2.cfg` keeps the controls one per line (`p1 b1 = key:A, pad:x`), along with the settings and the window size.

F2 runs the arcade's own test program (the game's settings, its book-keeping and the board's tests). Its EXIT goes
back to the game.

Each time it starts, the game checks GitHub for a newer release. When there is one, it offers to update itself, and
F1 shows it too (CHECK NOW in SETTINGS looks again); the release is checked against its signature before it's installed. `update_check = off` turns
the check off (PLAYING.md's Updates has the rest).

- `freeplay = on` (or F1's FREE PLAY): arcade free play, straight away
- `unlock = all` (or F1's UNLOCK BOSSES): open the hidden fighters. On the arcade that's the four it never
  opens; on the Dreamcast, both bosses, the two hidden stages and the options' secrets. None of it gets saved to the
  memory card.
- `match_type = ratio`, `3on3` or `single` (or F1's MATCH TYPE): the arcade's match, from the next start
- `boss_rush = on` (or F1's BOSS RUSH): games against the computer are all bosses, from the next game

Saves go next to the executable: the Dreamcast's memory card as `vmu_save_A1.bin` (the same format Flycast uses), and
the arcade's settings and book-keeping as `eeprom.bin` and `backup.bin`. The US disc keeps its own, as
`eeprom-0008.bin` and `backup-0008.bin`.

### Custom colours

You can give the fighters your own colours on Windows, Linux and the MiSTer. MISTER.md has the MiSTer's folder and menu.

1. Find or make a PNG of the fighter in the colours you want. It has to be an indexed PNG, which carries its own list
   of colours. PalMod saves these, and so do most galleries. Save the original picture, not a screenshot or a preview.
2. Put it in a folder named `palettes`, beside `cvs2.cfg`.
3. Name it after the fighter and the button you pick them with: `iori-hp.png`. The buttons are `lp`, `mp`, `hp`, `lk`,
   `mk`, `hk`, `ppp` and `kkk`. Plain `iori.png` is used for every button that has no file of its own.

Names like claw, boxer, dictator and gouki work too. You can add or change files while the game runs. They're read when
the fighter is picked.

In a netplay match, you and the other player see each other's colours. There's nothing to download: the game sends the
colours, never the file. F4, or **Palettes** under Display, chooses between everyone's colours, only yours, or none.
With none, yours aren't sent either.

If both players would look the same, player 2 keeps the game's own colours. The character select always shows the game's
own pictures. If a file isn't used, `cvs2.log` says why (`logs/last-run.log` on the MiSTer).

## Linux (32-bit x86)

This is the PC build for Linux, for a Steam Machine or any x86-64 system with 32-bit libraries. It's built as `i686`
like on Windows. `sh tools/linux/build.sh VERSION OUTDIR` builds the release in `tools/linux/Dockerfile`'s image and
writes `cvs2-linux-VERSION.tar.gz`: the Windows zip's files, with `CvS2-i686.AppImage` as the program. Run
from an AppImage, the game keeps its data, `cvs2.cfg` and saves in the AppImage's folder. The package also has
`cvs2-relay`, the netplay relay as one static 64-bit file (`tools/linux/relay.sh VERSION OUTDIR` builds it alone).

To build anywhere else, you need gcc's 32-bit libraries and an i686 SDL3:

    cmake -G Ninja -B build-linux -DCMAKE_C_FLAGS=-m32 -DCMAKE_PREFIX_PATH=SDL_PREFIX
    ninja -C build-linux

## 3DS (devkitARM, libctru, citro3d)

With `DEVKITPRO` set:

    cmake -G Ninja -B build-3ds -DCMAKE_TOOLCHAIN_FILE=port/cmake/3ds-native.cmake
    ninja -C build-3ds

That makes `cvs2.3dsx`, and `cvs2.cia` too if `makerom` and `bannertool` are on the path. The icon, banner, banner
sound and screen background are made at configure time by `port/tools/art.py` from `port/data/art`. Everything lives
in `sdmc:/3ds/cvs2`: `cvs2.cfg`, `roms/cvs2` and `disc` as on the PC, and `cvs2.log`.

The arcade version reads its decrypted image, which the first start makes from the CHD. It reads it through a cache,
with the 3DS's other CPU core reading ahead (`port/ctr/ctr_rom.c`). Memory is tight on an Old 3DS: the CIA asks for
the bigger memory mode and still only just fits, and the 3dsx doesn't get enough for the arcade, so there it only
plays the Dreamcast version. The arcade's test program shows its menu on the bottom screen.

## PSP (pspdev)

Dreamcast version only: the arcade version needs more memory than the PSP has to spare.

    psp-cmake -G Ninja -B build-psp
    ninja -C build-psp

That makes `EBOOT.PBP`. It goes in `ms0:/PSP/GAME/CVS2`, with the disc in its `disc` folder.

## MiSTer

The game runs on the MiSTer's ARM CPU, with the Pinedra GPU core drawing the picture. [MISTER.md](MISTER.md) is the
player's guide. `sh tools/mister/build.sh VERSION OUTDIR` (on Linux, or Git Bash with Docker Desktop) builds the
package the same way the releases are made: the game, the `MiSTer_CVS2` wrapper, and `cvs2-mister-VERSION.tar.gz`
with its setup script.

- Each version has its own menu entry under `_Other`. They all load Pinedra's core under one name, "CVS2 Pinedra",
  so they share one MiSTer.ini section and one button map. That section has the wrapper start the game in the
  entry's version. If the game's data is missing, the wrapper says so on the OSD.
- The picture is drawn with the OpenGL renderer, like the PC's fallback. It sorts see-through things a triangle at a
  time where the real hardware sorts a pixel at a time, so a couple of spots look a little different: the desert
  stage's jeep and the flames on the arcade title screen.
- Sound runs on its own thread now so it doesn't get held up by the graphics driver. It keeps a few frames buffered
  and nudges the speed a bit to stay in sync.
- The controls come from the wrapper, or straight from a keyboard or pad, laid out as on the PC.
- `games/cvs2/logs/last-run.log` has the start-up lines and any errors. The run before goes to `prev-run.log`, so
  after a netplay session that's where its log is.

The test switches are the PC's (`CVS2_FRAMES`, `CVS2_SHOT`, `CVS2_PRESS`, `CVS2_WAV`, `CVS2_SOUND=1`), plus:

- `CVS2_ARC_CHD=1`: read the arcade CHD directly and make no image (loads get much slower and the sound drops out)
- `CVS2_GL1=...`: the renderer's options, `less pool clut` by default (`order` sorts see-through things in the
  driver instead: slower, and it gets the desert jeep's crate wrong)
- `CVS2_STATS=n`: each part's time every n frames, the memory, and a line for each slow frame
- `CVS2_MRAUDIO=0`: make the sound but don't play it
- `CVS2_SNDTHREAD=0`: make the sound on the game's thread
- `CVS2_SNDFIFO=0`: run the sound thread at normal priority
- `CVS2_VSYNC=0`: pace the game by the clock
- `CVS2_FRAMELOG=file`: log each frame's parts
- `CVS2_PROF=file`: sample the CPUs, as address counts for `nm`

## Which game it runs

At start-up `cvs2` looks for each version's data. It only checks the files are there and the right size:

- the arcade's: `gdl-0007a.chd` or `gdl-0008.chd`, next to `cvs2gd.zip` or `cvs2.zip` or in a `cvs2`, `cvs2mf` or
  `cvs2gd` folder there, the way MAME keeps them; or `SNKGD_SL.BIN` (`SNKGD_SL_0008.BIN`)
- the Dreamcast's: the disc's files (`1ST_READ.BIN` and the rest), or an image of the disc in any of the forms above

If it finds one, it runs that one. If it finds both, it asks which to play, once, and remembers. If it finds neither,
its window says what each version needs and where to put it, and Enter looks again. It tells the two arcade discs
apart by the date in the image's header.

Settings in `cvs2.cfg`, and switches for a single run:

- `mode = arcade` or `dc`: which version to start when both are there (`--arcade` or `--dc` for one run)
- `version = auto`, `0007a` or `0008`: which arcade disc to play when both are there; `auto` means GDL-0007A
  (F1's ARCADE DISC sets it from the next start; `--version` or `CVS2_ARC_VERSION` for one run)
- `country = usa` or `japan` (or `CVS2_COUNTRY`): the arcade board's country, for both discs, on every host. By
  default it follows the disc: Japan for GDL-0007A and the USA for GDL-0008. Fightcade's board is Japan's.
- `arcade =` and `dc =`: where each version's data is

A build without the US disc's game (`-DCVS2_US=OFF`) says so when it finds that disc.

The game looks for each version's data in the first of these it's given: a `FOLDER` on the command line, then
`CVS2_ROM` or `CVS2_DC_DISC`, then `arcade =` or `dc =` in `cvs2.cfg`, then `roms/cvs2` and `disc`. `cvs2.cfg` is in
the executable's folder, and the folders it names are relative to that. Folders from the command line or an
environment variable are relative to the current folder. For example:

    # where each mode's data is, and the mode to start in when both are found
    arcade = D:/games/cvs2
    dc = D:/games/cvs2-disc
    mode = dc

While it runs, F9 switches to the other version if its data is there too. It's a fresh start: the port saves all the
game's data when it first starts and puts it back before the switch (`port/sys/restart.c`), so the other version
starts just as it would from the command line.
