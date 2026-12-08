# Capcom vs. SNK 2 - NAOMI and Dreamcast program source

**AI Disclosure**:
Yes, this used Claude.
The names in here are Capcom's wherever they could be found, so blame them for `pl0c.c` and `pshl27_`. The US PS2
version's program kept its symbols, which name about 9,700 of the routines and the fighters' files. The rest, and
every struct and field, are ours, written in Capcom's style. Blame us for those.

## What this is

This is *Capcom vs. SNK 2*'s program turned back into C source code. It builds three releases of the game, and each
one comes out exactly the same, byte for byte, as the one that shipped:

- the Japanese arcade disc, *Millionaire Fighting 2001* (GDL-0007A, MAME's `cvs2mf`)
- the American arcade disc, *Mark of the Millennium 2001* (GDL-0008, MAME's `cvs2`)
- the Japanese Dreamcast disc

```
SNKGD_SL.BIN   159,383,552 bytes   sha1 0c2b935ae3cfb6c85410a209fec4eab497066d84   the Japanese arcade game image, as the GD-ROM has it
SNKGD_SL.BIN   159,383,552 bytes   sha1 27186663ebae9e8c7206327ba012296b63c29568   the same, decrypted
SNKGD_SL.BIN   159,383,552 bytes   sha1 ce1af4eaf9add2cacfc9a0c728263d9e9c12c631   the American arcade game image, as the GD-ROM has it
SNKGD_SL.BIN   159,383,552 bytes   sha1 1258fc29838da2b7d1202474df2e71be9615350f   the same, decrypted
1ST_READ.BIN     2,387,249 bytes   sha1 9ffd21399fdf3dfcdacaddfc1bb6e0dc9cfc28a8   the Dreamcast disc's program
```

Most files are shared by all three. Where a version differs, the file marks it: `TARGET_DC` for the Dreamcast,
`TARGET_US` for the American disc, and `CVS2_REV2` for changes those two share.

The same C runs on other machines too. `ports/` builds PC, Linux, 3DS, PSP and MiSTer versions, which play from your
own disc.

It follows the Marvel vs. Capcom 2 decomp, which is for the same arcade board and compiler. It borrows that
project's layout, style and tools, and its names where the two games share code.

This is release 0.1. All three programs build exactly, and the ports play all three (the PSP only plays the
Dreamcast version).

For a tour of how the game itself works (grooves, ratios, hit boxes, damage, how the computer plays), read
`docs/HOW_THE_GAME_WORKS.md`.

## Choose your version

To build an exact copy of an original program:

- the Japanese arcade GD-ROM, GDL-0007A (MAME's `cvs2mf`): [Building](#building)
- the American arcade GD-ROM, GDL-0008 (MAME's `cvs2`): [The American version](#the-american-version)
- the Dreamcast's Japanese disc: [The Dreamcast version](#the-dreamcast-version)

These need Windows, Hitachi's compiler and Sega's SDK libraries. We can't include those here, but the sections below
say where to find them.

To play the game on another machine, build a port:

- PC (Windows) and Linux: [ports/README.md](ports/README.md)
- Nintendo 3DS: [ports/3DS.md](ports/3DS.md)
- PSP: [ports/PSP.md](ports/PSP.md) (the Dreamcast version)
- MiSTer: [ports/MISTER.md](ports/MISTER.md) (each version has its own launcher)

The ports only need their own tools, which ports/README.md lists. The releases have them ready to play.

To play it just like the arcade, at the board's own speed and with its pixels and sound timing, see "As the arcade"
in the PC port's PLAYING.md and in ports/MISTER.md.

## Building

This builds the Japanese arcade disc. The next section says what changes for the American one.

The arcade disc holds one big encrypted file, `SNKGD_SL.BIN`. The key is in the game's PIC, a small chip that came
with it. Inside the file are the game, the operator's test menu and the game's data. This source builds the game, the
test menu and the fighters' data. Everything else (pictures, sound and so on) comes from your own disc.

You need:

- Windows (the compiler's tools are Windows programs)
- Python 3 with pycryptodome (`pip install pycryptodome`)
- your own disc and PIC
- these files from Sega's SDKs, which are on the Internet Archive

From the item `NaomiSDK`:

- `archive/hitachi/pcv51r08.zip` - the compiler, sha1 104e78c75f83a70b023850daa1ea3b729e852ab2
- `archive/hitachi/pcv51r01.zip` - an older release of the compiler, for the sound library, sha1
  d219742f1388d67db84252bebc25739d4384f191
- `archive/naomi/libwin.zip` - Sega's NAOMI libraries, sha1 a8723959364f9793d0185a73889d64706108b2d1

From the item `dc_sdks` (the Dreamcast SDK, whose libraries the NAOMI shares):

- "Sega Katana Development Software - Release 10.zip", sha1 6b063a04e543f851ace49e5aef49488e4d976ce4: you need its
  `Lib` folder. The zip holds a disc image with an installer; install it to `C:\KATANA`.

It has to be these exact versions. Any other compiler or library builds different code.

Then:

1. Put your `gdl-0007a.chd` and the PIC, `317-5078-com.pic`, in `rom/`. The PIC can be loose or inside a zip of the
   set (`cvs2.zip`, `cvs2mf.zip` or `cvs2gd.zip`). The CHD can also go in `rom/cvs2mf/`, the way MAME keeps it.
2. Unpack the zips and tell the build where they are. `SHC` is the compiler's `bin` folder, `SHC_5_1R01` is the
   older release's, and `SDK_LIBS` is four library folders, in this order:

       set SHC=C:\pcv51r08\bin
       set SHC_5_1R01=C:\pcv51r01\bin
       set SDK_LIBS=C:\libwin\lib\zero;C:\libwin\lib;C:\libwin\libsrc\libjamma\zero;C:\KATANA\Lib

   You can also set `ROM_DIR` if your disc isn't in `rom`, and `PYTHON` if Python isn't just `python`.
3. Run `build.bat` (or `make`). With `make`, putting the variables on its command line works better, especially
   when you run MSYS2's make from another shell:

       make SHC=C:/pcv51r08/bin SHC_5_1R01=C:/pcv51r01/bin "SDK_LIBS=C:/libwin/lib/zero;C:/libwin/lib;C:/libwin/libsrc/libjamma/zero;C:/KATANA/Lib"

The build takes what it needs from your disc, builds the two programs, puts the image back together and checks it.
It prints a SHA-1 line for each of these:

    build/cvs2.bin               1,623,468 bytes   sha1 c3a46a43f54d3002ffd1cf7b33774e874d90d1fb   the image's head and the game program
    build/cvs2test.bin             222,544 bytes   sha1 a12c0ea32ef417ed241ae96e3a903014ad43df05   the test program
    build/SNKGD_SL.BIN         159,383,552 bytes   sha1 27186663ebae9e8c7206327ba012296b63c29568   the image, decrypted
    build/gdrom/SNKGD_SL.BIN   159,383,552 bytes   sha1 0c2b935ae3cfb6c85410a209fec4eab497066d84   the image encrypted again, as the GD-ROM has it

The last one is encrypted again with your PIC's key, so it's the same file the disc has.

Instead of the CHD, `rom/` can hold `SNKGD_SL.BIN` itself (encrypted or already decrypted), and the PIC can be loose.
To check your own files:

    gdl-0007a.chd                   sha1 2c7969edc7ce9af1101d4803b47b321dc05503e8   (the SHA1 that chdman info shows)
    317-5078-com.pic   16,384 bytes   sha1 0882d0e12ca4fb81dda2268cd12724a10278c220

## The American version

The American disc came out about a month after the Japanese one. The test menu and Sega's libraries are the same.
Some of the game's code and some fighters' data changed, mostly the same way as in the Dreamcast version.

It needs the same zips, variables and PIC as the Japanese build. Put your `gdl-0008.chd` in `rom/` next to the PIC
(or in `rom/cvs2/`), and run `build.bat us` (or `make us`). It prints:

    build/cvs2us.bin                1,626,828 bytes   sha1 8d14c4f59472643b65b5d519a8efee73e2e5c0e2   the image's head and the game program
    build/cvs2test.bin                222,544 bytes   sha1 a12c0ea32ef417ed241ae96e3a903014ad43df05   the test program, the Japanese disc's
    build/us/SNKGD_SL.BIN         159,383,552 bytes   sha1 1258fc29838da2b7d1202474df2e71be9615350f   the image, decrypted
    build/us/gdrom/SNKGD_SL.BIN   159,383,552 bytes   sha1 ce1af4eaf9add2cacfc9a0c728263d9e9c12c631   the image encrypted again, as the GD-ROM has it

To check your disc:

    gdl-0008.chd   sha1 a45c7df4ca6692ff0d1a34f8269e17760fbd3a04   (the SHA1 that chdman info shows)

## The Dreamcast version

The same source builds the Japanese Dreamcast disc's program too. It's the arcade game with a home menu around it:
options, training, survival, replays, colour and groove edits, memory card saves, a Neo Geo Pocket link and online
play over the modem. Most of its files are the arcade's own. The ones only the home version has are in `src/dc`.

    1ST_READ.BIN    2,387,249 bytes   sha1 9ffd21399fdf3dfcdacaddfc1bb6e0dc9cfc28a8

You need the arcade's zips, plus these for the libraries only the Dreamcast has:

- from the item `NaomiSDK`: `archive/hitachi/pcv5r28.zip`, sha1 fb6c49b2c8dba63e26ea59f41bdda080f4872217, an older
  compiler that built Sega's modem library
- from the item `dc_sdks`:
  - "Sega Katana Development Software - Release 9.zip", sha1 a8b0d630851bd90b39dceb65cd2957bd13208383: its `Lib`
    folder (`sh4nlfzz.lib`). Install it to its own folder (`C:\KATANA_R9`).
  - "Sega Katana Development Software - Release 11b.zip", sha1 d74b6a0e9e8b7cfc22a930579a1413bce5139cb0: its
    `Lib` folder (`modem.lib`). Its installer picks `C:\KATANA` unless you change it, so give it its own folder
    (`C:\KATANA_R11b`).
  - "Dreamcast SDK (Sega Library) Ver.1.55J (Vol.2) (For SHC Users) (Japan)_redump.zip", sha1
    8f972a622c550dad7d22c928870c5ebca2aa4d24: a CD image. You need its `optionlib/drepass/lib` folder
    (`sg_dpldr.lib`).
- `naomi_dc_000920.zip`, sha1 4db29373afb7a1e576c59a4f8f567f392cc8f2b3: open `adxlib/adx593.LZH` inside it (7-Zip
  can) and take its `lib/sh4` folder (`cri_adxn.lib`)
- `kunoichi202.zip`, sha1 e7576a9519a42b4282d9ba866d27602f457950a1, Sega's SDK 2.00F: its `lib.kn` folder
  (`adx_sofdec_mwk2.lib`)

Keep `SHC` and `SHC_5_1R01` as they are for the arcade. Set `SHC_5_0R28` to the `bin` folder from `pcv5r28.zip`, and
`SDK_LIBS` to nine folders: the arcade's four, then ADX 5.93, Katana R9, Sega Library 1.55J, Kunoichi and Katana
R11b:

    set SHC=C:\pcv51r08\bin
    set SHC_5_1R01=C:\pcv51r01\bin
    set SHC_5_0R28=C:\pcv5r28\bin
    set SDK_LIBS=C:\libwin\lib\zero;C:\libwin\lib;C:\libwin\libsrc\libjamma\zero;C:\KATANA\Lib;C:\adx593\lib\sh4;C:\KATANA_R9\Lib;C:\sl155j\optionlib\drepass\lib;C:\kunoichi202\lib.kn;C:\KATANA_R11b\Lib

Then run `build.bat dc` (or `make dc`, with those four variables on its command line). It writes
`build/1ST_READ.BIN` and checks its SHA-1. It doesn't need your disc. The arcade builds still work with all nine
folders set.

## Things that were learned on the way

- **No text was left behind.** Marvel vs. Capcom 2's cartridges still had bits of the developers' files in them,
  like a list of source files and the compiler's options. These discs have nothing like that, so the names and the
  way the code splits into files came from the code itself (see [Names](#names)).
- **A file has to be written from its first routine.** The compiler shares constants between routines in the same
  file, so a routine only matches once everything before it in its file does.
- **Very big routines don't get optimised.** Those only match if the C is shaped much like Capcom's.
- **Some matches need a line that never runs.** A few routines only match with a dead `if( 0 )` statement, marked
  "left out of the build". Nobody's found a more natural way to write them yet, so they're a good place to start
  helping.
- **Not every library used the same compiler.** The sound library and the Dreamcast's modem library were built with
  older releases. A file called `shc` in a library's folder names the release it needs.
- **The Dreamcast's network libraries aren't in any SDK.** A later SDK shares most of their parts, so those link
  from it, and the rest were decompiled.

## Layout

    src/           game code, a file for each of Capcom's modules
    src/lib/       the modules of Sega's libraries that the SDK has no matching version of (see Sega's libraries)
    src/test/      the test menu's own code
    src/dc/        the files only the Dreamcast version has (src/dc/lib: its builds of Sega's and the
                   network libraries' modules)
    include/       headers; player.h includes the shared ones (pl_work.h has PLAYER_WORK)
    data/          the fighters' data, a file for each part of each fighter's pack (tools/chrpack.py packs them)
    docs/          HOW_THE_GAME_WORKS.md: a tour of the game's code
    cvs2.sub       link order and section addresses (cvs2test.sub for the test menu, cvs2us.sub for the
                   American disc, cvs2dc.sub for the Dreamcast)
    functions.tsv  every routine of the game program: address, size, name, file (functions_test.tsv: the
                   test menu's; functions_us.tsv: the American disc's; functions_dc.tsv: the Dreamcast's)
    tools/         cvs2rom.py (with chd.py): reads your disc; chrpack.py: packs the fighters' data
    rom/           your disc and PIC go here
    symbols.txt    every named address of the arcade's game program (symbols_test.txt: the test menu's,
                   symbols_us.txt: the American disc's, symbols_dc.txt: the Dreamcast's)
    pointers.tsv   the words of the arcade's program that hold addresses, and those addresses
                   (pointers_test.tsv, pointers_us.tsv, pointers_dc.tsv: the others'), which a port needs
                   to load the program's data
    ports/         the ports

Each fighter's code is in `src/plNN.c`, where NN is its number in hex (`pl00.c` is Ryu, `pl0c.c` is Cammy). Its
shots are in `pshlNN.c` and its other effects in `plsNN.c` and `shlNN_*.c`. Code all the fighters share is in
`pl_*.c`.

## Names

The arcade and Dreamcast discs have no names in them at all. But the US PS2 version kept Capcom's names for its
routines, and we matched its routines up with ours. So names come from these places, in this order:

- **The PS2 version.** Capcom's own names for most of the routines, and for the fighters', shots', effects' and
  stages' files.
- **Capcom Fighting Evolution.** It shares a lot of code with CvS2 and its debug info still has the struct and field
  names, so it fills in names where the code does the same thing.
- **Marvel vs. Capcom 2.** Its decomp has Capcom's own names from text left in its cartridges (`PLAYER_WORK`,
  `routine_2`). The two games share some code and a lot of their structs, so those keep the same names here.
- **Street Fighter III: Third Strike.** The fighters' code is closer to Capcom's older arcade games, and Third
  Strike's symbols name the same things.
- **What the code does.** Everything else, in the same style. A field we don't understand yet is called `unk_` plus
  its offset.

The other file names are ours, in Marvel vs. Capcom 2's style (`pl_main.c`, `s_play.c`).

## Compiler

The same C can come out as different machine code with another compiler version or other options. We don't know
this game's own options, but Marvel vs. Capcom 2's were left in its ROM, and they build this game exactly:

    -cpu=sh4 -endian=little -fpu=single -round=nearest -macsave=0 -pic=0 -optimize=1 -size -string=const -extra=a=400

Everything here builds to the exact bytes, and nothing gets patched afterwards. The few assembler files (`.src`)
were written in assembler to begin with.

A few files were compiled against slightly different headers, most likely because a prototype changed and a file
wasn't rebuilt. `include/player.h` says where.

## Sega's libraries

This part is for anyone taking apart another NAOMI or Dreamcast game.

A NAOMI game also has Sega's libraries built into it: the graphics driver, the system library, the NAOMI libraries
and the compiler's own run-time. Sega's SDKs are on the Internet Archive and still link, so try that first: find
each library module in the program and link Sega's own copy. Most of this game's library code comes straight from
the SDK zips, and `cvs2.sub` names each module it takes.

The catch is that some of the game's libraries are older than the SDK's. Their build dates are still in the
program:

    NAOMI LIBRARY Ver 0.9 AM R&D          Apr 10 2000
    kd, syChain, syHw, syInt, syTmr       Apr 10 2000 (the "am" builds)
    NLOBJPUT Ver 0.99 SOFT R&D1           Feb 21 2000
    libintr 1.051, libspr 0.2             Feb 21 2000
    nlam Ver 1.00                         Nov 08 1999
    libsnd Ver.1.05a                      Mar 16 2001
    syRtc 1.02                            May 31 1999

And on the Dreamcast:

    ntPpp, ntTcp and the rest 1.07        Apr 2000 (ACCESS's network libraries)
    modem REV 1.0309, mdmAPI 4.06
    ADX 5.94, ADXF 5.78                   Oct 11 2000 (CRI's)
    syCom 0.42                            Aug 01 2001, built with the game

Search your own program for `Build:` and `Ver` to see which ones you have.

Where the SDK's copy is too new to match, we decompiled the module. Those are in `src/lib` and `src/dc/lib`, one
folder per library. If your game is from around the same time, they might be just what you're missing.

A few tips that should hold for other games too:

- **Each library has its own compiler options**, not the game's. They're in `src/lib/LIBRARY/options`, or in a
  `MODULE.options` file for a module built differently.
- **The SDK has two builds of each library**, `lib` and `lib/zero`. Some modules match one and some the other.
- **Some modules were written in assembler**, so they're `.src` files here. A few C modules use
  `#pragma inline_asm`, which the build handles by going through the assembler.
- **SHC fills bit-fields from the top.** The first field declared is the byte's highest bit.

## Contributing

Issues are turned off for now. They'll open once the first release has had time to settle.

Everything has to keep matching exactly. After a change, build and check that the SHA-1 lines still match. If you
change a file the Dreamcast shares, check `build.bat dc` too. The ports build from the same files.

Good changes make the code easier to read: a better name, a field worked out, or a clearer way to write a routine
that still builds the same bytes.

A "fake" match is code that builds the right bytes but probably isn't what Capcom wrote, like an odd loop or a local
that's never used. Some routines only match that way for now. Getting rid of those, or explaining them, is very
welcome.

## License

GNU Affero General Public License v3.0 (`LICENSE`). `NOTICE.md` lists what the license doesn't cover, and
`ports/NOTICE.md` lists what the ports take from elsewhere.
