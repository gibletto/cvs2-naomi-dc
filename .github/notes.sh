#!/bin/sh
# usage: .github/notes.sh release|nightly VERSION [TAG]   (from the tree's root)
# A release's notes on stdout: for a release, what's new from TAG's message (an annotated tag's, else its commit's);
# for a nightly, the commit it was built from and a link to the latest release (GH_REPO: owner/name). Then the install
# steps, each package named with VERSION.
rc=
kind=${1:?usage: notes.sh release|nightly VERSION [TAG]} version=${2:?usage: notes.sh release|nightly VERSION [TAG]}
if [ "$kind" = nightly ]; then
    cat <<EOF
**Nightly build: untested, for trying what's new.** Built from \`main\` at $(git rev-parse --short=7 HEAD) on $(date -u +%F). It can have
bugs the releases don't; for playing, take the [latest release](https://github.com/${GH_REPO:?set GH_REPO}/releases/latest).
EOF
else
    cat <<EOF
**Capcom vs. SNK 2 $version for Windows, Linux, the 3DS, the PSP and the MiSTer**, built from the decompiled source.

New in $version:

EOF
    git tag -l --format='%(contents)' "${3:-$version}" | sed '/^-----BEGIN PGP SIGNATURE-----$/,$d'
    # FBI's remote install: the code always names the latest release's cvs2.cia
    repo=${GH_REPO:-$GITHUB_REPOSITORY}
    case $version in *-rc*) rc=1 ;; esac
    [ -n "$rc" ] && cat <<EOF

**This is a release candidate, for trying before $(echo "$version" | sed 's/-rc.*//') is out.** The games' own updaters don't offer it, so install it by hand, as below.
EOF
    [ -z "$rc" ] && [ -n "$repo" ] && cat <<EOF

**3DS:** install straight from FBI: Remote Install, Scan QR Code, and scan this. It always fetches the latest release's \`cvs2.cia\`.

![FBI QR code for the latest cvs2.cia](https://raw.githubusercontent.com/$repo/main/ports/port/ctr/cia/install-qr.png)
EOF
fi
mister="updating from 0.7 or later, run \`cvs2_update\` from the Scripts menu: it downloads the latest release, checks it and installs it. Your settings, saves, ROMs and disc are kept. A new install, or from before 0.7: install"
[ -n "$rc" ] && mister="to update, copy \`cvs2-mister-$version.tar.gz\` and \`cvs2_setup.sh\` into \`/media/fat/Scripts\` and run \`cvs2_setup\` from the Scripts menu. Your settings, saves, ROMs and disc are kept. A new install: install"
cat <<EOF

## Install

- **Windows:** unzip \`cvs2-windows-$version.zip\` anywhere and run \`cvs2.exe\`. Put MAME's \`gdl-0007a.chd\` (or the US disc's \`gdl-0008.chd\`) and \`cvs2gd.zip\` in \`roms/cvs2\` beside it, and/or your Japanese Dreamcast disc (a CHD, GDI, CUE/BIN or ISO image, or its files) in \`disc\`. \`PLAYING.md\` has the keys and settings. Upgrading: copy your \`roms\` and \`disc\` folders, \`cvs2.cfg\` and saves (\`backup.bin\`, \`eeprom.bin\`, \`vmu_save_A1.bin\`) into the new folder.
- **3DS:** copy the zip's \`sd\` folder to the root of the SD card and install \`cvs2.cia\` with FBI. Put MAME's \`gdl-0007a.chd\` (or the US disc's \`gdl-0008.chd\`) and \`cvs2gd.zip\` in \`sdmc:/3ds/cvs2/roms/cvs2/\`, and/or the disc (an image, or its files) in \`sdmc:/3ds/cvs2/disc/\`. Sound needs \`sdmc:/3ds/dspfirm.cdc\` (dump it with DSP1).
- **PSP:** copy the zip's \`PSP\` folder to the root of the memory stick, so the game is in \`ms0:/PSP/GAME/CVS2/\`, and put your Japanese Dreamcast disc in \`ms0:/PSP/GAME/CVS2/disc/\`: a CHD, GDI, CUE/BIN or ISO image, or its files.
- **Linux** (32-bit x86, for a Steam Machine or Steam Deck, or any x86-64 system with Steam's 32-bit libraries): unpack \`cvs2-linux-$version.tar.gz\` in your home folder and run \`CvS2-i686.AppImage\`. Put MAME's \`gdl-0007a.chd\` (or the US disc's \`gdl-0008.chd\`) and \`cvs2gd.zip\` in \`roms/cvs2\` beside it, and/or your Japanese Dreamcast disc in \`disc\`. On a Steam Machine, do this in Desktop Mode, then in Steam choose "Add a Non-Steam Game", Browse, and pick the \`.AppImage\` to play it in Game Mode. \`PLAYING.md\` has the rest.
- **MiSTer:** $mister the Pinedra GPU core first (release 20261123 or later). Then copy \`cvs2-mister-$version.tar.gz\` and \`cvs2_setup.sh\` into \`/media/fat/Scripts\` and run \`cvs2_setup\` from the Scripts menu, which also adds \`cvs2_update\` for later updates. Put MAME's \`gdl-0007a.chd\` (or the US disc's \`gdl-0008.chd\`) and \`cvs2gd.zip\` in \`/media/fat/games/cvs2/roms/cvs2/\`, and/or your Japanese Dreamcast disc in \`/media/fat/games/cvs2/disc/\`, and start "CVS2 Arcade (Pinedra)", "CVS2 Arcade USA (Pinedra)" or "CVS2 Dreamcast (Pinedra)" under _Other.

Each package has a \`.sha256\` beside it. Built again from the tag, every package comes out the same, byte for byte, but \`cvs2.cia\` and the 3DS zip that holds it: makerom gives each CIA its own ticket and title metadata, with the same program inside.

**No game data included.**
EOF
