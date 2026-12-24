# Notices

## No game data

This repository holds source code only. The game's program, graphics and sound come from the user's own copy,
read at start-up: the arcade's GD-ROM and PIC from MAME's set, or the Japanese Dreamcast disc.

## port/data/art

`cvs2_logo.png` (the game's logo) and `cvs2_icon.png` (an icon with the logo and Chun-Li) are Capcom's and SNK's
trademarks and artwork, used only to name the game in the packages' icons and banners (`port/tools/art.py`).
`truelove.wav`, the 3DS banner's and the PSP XMB's music, is the project's own. The PSP's `port/psp/SND0.AT3`
is made from it with [atracdenc](https://github.com/dcherednik/atracdenc). `background.png`, the yellow diamonds
behind the 3DS's and the PSP's own screens and the XMB, is the project's own too.

## port/naomi/naomi_gd.c

Where the DIMM board's DES key lies in the PIC is as MAME's `naomigd.cpp` reads it (BSD-3-Clause).

## port/render/rd_gpu_shaders.h

Compiled from `rd_gpu.hlsl`, `rd_gpu_resolve.hlsl` and `rd_gpu_count.hlsl` by Microsoft's fxc and dxc
(`port/tools/gpu_shaders.sh`); nothing else.

## port/sdl/menu_font_ja.inc

The menus' Japanese letters are from M+ BITMAP FONTS 2.2.4, Copyright 2002-2005 COZ (Debian's
[xfonts-mplus](https://deb.debian.org/debian/pool/main/x/xfonts-mplus/), `mplus_j10r.bdf`). Its licence: "Unlimited
permission is granted to use, copy, and distribute it, with or without modification, either commercially and
noncommercially. THESE FONTS ARE PROVIDED "AS IS" WITHOUT WARRANTY." `tools/menu_font_ja.py` takes the letters the menus
use.

## Libraries

The PC build links [SDL](https://libsdl.org), and the Windows and Linux releases carry it (`SDL3.dll`,
`libSDL3.so.0` in the AppImage). The 3DS build links devkitPro's [libctru](https://github.com/devkitPro/libctru) and
[citro3d](https://github.com/devkitPro/citro3d). All three are under the zlib license. The PSP build links
[PSPSDK](https://github.com/pspdev/pspsdk)'s libraries (BSD). The MiSTer package's `MiSTer_CVS2` is built from
[Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer), and carries its licence and source (`MISTER.md`).

The Linux AppImage starts with [AppImage's type-2 runtime](https://github.com/AppImage/type2-runtime) (release
20251108, unchanged; MIT), which carries libfuse (LGPL-2.1) and squashfuse (BSD-2-Clause); their sources are there.
It also carries Debian bullseye's [libxkbcommon](https://xkbcommon.org) (MIT), for SDL's Wayland.

`port/ext/libchdr` is [libchdr](https://github.com/rtissera/libchdr) (BSD-3-Clause), for reading the arcade's
GD-ROM and a disc image in a CHD, with the decoders it carries: the LZMA SDK's (public domain), miniz (Unlicense),
zstd's (BSD-3-Clause, or GPLv2) and dr_flac (public domain, or MIT-0). Their licenses are in their files there.

`port/ext/gekkonet` is [GekkoNet](https://github.com/HeatXD/GekkoNet) (BSD-2-Clause), with zpp_bits (MIT), for
netplay's sessions; it has local changes, listed in its `VERSION.txt`. `port/ext/monocypher` is
[Monocypher](https://monocypher.org) 4.0.3 (BSD-2-Clause or CC0), for netplay's encryption.

Capcom vs. SNK 2 and Capcom are trademarks of Capcom; SNK is a trademark of SNK Corporation. This project is not
affiliated with or endorsed by Capcom, SNK or Sega.
