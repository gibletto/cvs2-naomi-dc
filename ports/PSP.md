# Capcom vs. SNK 2 on the PSP

This plays the Dreamcast version (*Millionaire Fighting 2001*). The arcade version needs more memory than the PSP has
to spare, so the PSP only plays the Dreamcast one. No game data comes with it: you need the Japanese Dreamcast disc.

It's made for a PSP-2000, PSP-3000 or PSP Go with custom firmware. It also runs in the PPSSPP emulator (set Settings,
System, PSP model to PSP-2000/3000). At the PSP's normal clock, fights run a bit slow. Set the CPU clock to 333 in
the options (below) and they run at close to full speed. The VS screen still pauses for a moment on its fade.

## The game's data

    ms0:/PSP/GAME/CVS2/
        EBOOT.PBP
        disc/           the Japanese Dreamcast disc: an image of it, or its files (1ST_READ.BIN and the rest)
        cvs2.cfg        settings
        env.txt         switches such as CVS2_DISC_PACK=0, one NAME=value a line (optional)
        cvs2.log        the last run's log

Put the disc in `disc/`: a CHD, a GDI with its tracks, a CUE with its BINs, an ISO (or BIN) of track 3, or the files
already extracted.

Opening files on a memory stick is slow, so the game reads the disc from a single file:

- A GDI, CUE or ISO is read where it is.
- A CHD is unpacked once, on the first start, into `disc/CVS2DISC.PAK` (about 220 MB).
- Loose files are copied once into that same pack, on a "ONE-TIME DISC PACK" screen that takes about a minute.

About the pack:

- It needs 230 MB free on the memory stick. If there isn't room, the game says so, reads the loose files as they
  are, and makes the pack on a later start.
- Once it's made, you can delete everything in `disc/` except `CVS2DISC.PAK`.
- If it fails for some other reason, `disc/CVS2DISC.NO` says why. Delete that file to try again.

Switches for `env.txt`:

- `CVS2_DISC_PACK=0`: don't use the pack; read the loose files. You can then delete the pack.
- `CVS2_DISC_IN_PLACE=0`: unpack an image into the pack instead of reading it where it is.

## Controls

| Button               |                                   |
|----------------------|-----------------------------------|
| D-pad, analog stick  | move                              |
| Square Triangle L    | light, medium, heavy punch        |
| Cross Circle R       | light, medium, heavy kick         |
| START                | start                             |
| SELECT + TRIANGLE    | options (the game stops)          |
| SELECT + CROSS       | quit                              |

The buttons are the Dreamcast pad's X Y L A B R, in that order.

## Settings

SELECT + TRIANGLE opens the options over the game, for the CPU clock, the screen and the volume. START goes back to
the game.

Settings are kept in `cvs2.cfg`, one `key = value` per line. The first start writes every setting into it, commented
out, with its default and a note. To change one, remove the `#` at the start of its line and set the value. A newer
version adds its new settings at the end and leaves yours alone.

- `clock = 222`, `266` or `333`: the CPU speed in MHz. 222, the PSP's normal speed, is the default. A new clock
  takes effect the next time you start the game.
- `scale = stretch`: fill the screen. By default it keeps 4:3, with CvS2's diamonds in the bars on each side.
- `volume = 0` to `100`: the game's volume (100, the default, is the arcade's own level).
- `pillars = off`: leave the side bars black.
- `sound_limit = off`: let loud voices clip over the music, like the arcade board's own mix. It's on by default,
  which keeps the sound in range.
- `unlock = all`: open Shin Akuma, God Rugal, the hidden stages and the options' secrets. Set it in the file; it takes
  effect the next time you start the game. The memory card only keeps what you really won. The default, `earned`,
  leaves them for you to win.

## Building it

With pspdev (the decompilation in the folder above, or `-DCVS2_DECOMP=path`):

    psp-cmake -G Ninja -B build-psp
    ninja -C build-psp

That makes `build-psp/EBOOT.PBP`. Its XMB icon and background are made from `port/data/art` (by `port/tools/art.py`)
when you configure, and its XMB music is `port/psp/SND0.AT3`.
