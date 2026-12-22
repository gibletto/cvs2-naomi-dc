#!/bin/bash
# cvs2_setup.sh - Capcom vs. SNK 2 on the Pinedra GPU, from MiSTer's Scripts menu (MISTER.md).
#
#     cvs2_setup.sh [PACKAGE]      install or update from PACKAGE, else the newest cvs2-mister-*.tar.gz
#                                  beside this script, in /media/fat or on a USB drive
#     cvs2_setup.sh --update       the latest release from GitHub, downloaded, checked and installed (cvs2_update.sh
#                                  in the Scripts menu runs this); --update --force installs it again
#     cvs2_setup.sh --uninstall    our files and MiSTer.ini's [CVS2 Pinedra] removed; the game's data,
#                                  saves and settings in games/cvs2 stay
#
# The package holds files below /media/fat, games/cvs2/MANIFEST (each one's SHA-256 and path) among them. Only
# those files are written, and only the files a version before listed are removed. MiSTer.ini gets [CVS2 Pinedra]
# appended, once, after a dated copy of it is kept beside it. The ROMs, the disc, cvs2.cfg, env.txt and the saves
# are never touched. Log: games/cvs2/logs/install.log.
#
# For tests: CVS2_FAT=DIR installs into DIR instead of /media/fat.
FAT=${CVS2_FAT:-/media/fat}
GAME=$FAT/games/cvs2
INI=$FAT/MiSTer.ini
SECTION='CVS2 Pinedra'
STAGE=$FAT/.cvs2_stage
DOWNLOAD=$FAT/.cvs2_download
REPO=https://github.com/gibletto/cvs2-naomi-dc
LOG=$GAME/logs/install.log
TESTED=20261123

say() {
	echo "$*"
	[ -d "$GAME/logs" ] && echo "$(date '+%F %T') $*" >> "$LOG"
}
refuse() {
	say "$*"
	say "Nothing was changed."
	rm -rf "$STAGE" "$DOWNLOAD"
	exit 1
}
fail() {
	say "ERROR: $*"
	say "The installation did not finish. Run it again; the log is $LOG."
	rm -rf "$STAGE" "$DOWNLOAD"
	exit 1
}

# 0 when one of the paths is there
lists() {
	timeout 10 ls "$1" 2> /dev/null | grep -iqE "$2"
}
has_section() { grep -q "^\[$SECTION\]" "$INI" 2> /dev/null; }

ini_backup() {
	[ -f "$INI" ] || return 0
	b="$INI.cvs2-$(date +%Y%m%d-%H%M%S)"
	cp -p "$INI" "$b" || fail "MiSTer.ini could not be copied"
	say "MiSTer.ini kept as $(basename "$b")."
}

# a manifest's paths: each relative, below FAT, none climbing out
paths() {
	cut -c67- "$1" | grep -v -e '^/' -e '\.\.' -e '^$'
}

pinedra() {
	# its core: config/Pinedra Collection.rbf, before release 20261122 config/Pinedra Config.rbf
	[ -f "$FAT/pinedra/lib/libGL.so.1" ] &&
		{ [ -f "$FAT/pinedra/config/Pinedra Collection.rbf" ] || [ -f "$FAT/pinedra/config/Pinedra Config.rbf" ]; } ||
		refuse "Pinedra GPU is not installed (no $FAT/pinedra/lib/libGL.so.1). Install it first, then run this again."
	# VERSIONS: "release 20261115", "core 0.12.0", "driver 0.4.1" and the rest, a line each; VERSION: the release
	release=$(sed -n 's/^release //p' "$FAT/pinedra/VERSIONS" 2> /dev/null)
	[ -n "$release" ] || release=$(head -n 1 "$FAT/pinedra/VERSION" 2> /dev/null)
	core=$(sed -n 's/^core //p' "$FAT/pinedra/VERSIONS" 2> /dev/null)
	driver=$(sed -n 's/^driver //p' "$FAT/pinedra/VERSIONS" 2> /dev/null)
	say "Pinedra GPU ${release:-of an unknown release} (core ${core:-?}, driver ${driver:-?})."
	if [ -z "$release" ] || [ "$release" -lt "$TESTED" ] 2> /dev/null; then
		say "This version was tested with Pinedra GPU $TESTED; update Pinedra if the game does not start."
	fi
}

find_package() {
	# shellcheck disable=SC2012
	ls -t "$(dirname "$0")"/cvs2-mister-*.tar.gz "$FAT"/cvs2-mister-*.tar.gz /media/usb*/cvs2-mister-*.tar.gz \
		2> /dev/null | head -n 1
}

uninstall() {
	[ -f "$GAME/MANIFEST" ] || refuse "Capcom vs. SNK 2 is not installed here."
	if has_section; then
		ini_backup
		# the section is ours from its header to the next one
		awk -v s="[$SECTION]" '/^\[/ { h = $0; sub(/[ \t\r]+$/, "", h); skip = h == s } !skip' "$INI" > "$INI.cvs2-new" &&
			cat "$INI.cvs2-new" > "$INI" && rm -f "$INI.cvs2-new" || fail "MiSTer.ini could not be written"
		say "[$SECTION] is out of MiSTer.ini."
	fi
	paths "$GAME/MANIFEST" | while IFS= read -r p; do rm -f "$FAT/$p"; done
	rm -f "$GAME/MANIFEST" "$FAT/config/$SECTION".*
	rmdir "$GAME/bin" "$GAME/licenses/MiSTer_CVS2/source" "$GAME/licenses/MiSTer_CVS2" "$GAME/licenses" 2> /dev/null
	sync
	say "Removed. The game's data, saves and settings are still in $GAME: delete that folder to remove them too."
}

install() {
	pkg=$1
	[ -z "$pkg" ] || [ -f "$pkg" ] || refuse "No package $pkg."
	[ -n "$pkg" ] || pkg=$(find_package)
	[ -n "$pkg" ] || refuse "No cvs2-mister-*.tar.gz found: put it beside this script (in Scripts) and run this again, or run cvs2_update to download the latest."
	say "Package: $pkg"
	pidof cvs2-pinedra MiSTer_CVS2 > /dev/null && refuse "The game is running: quit it first."
	pinedra

	need=$(($(du -k "$pkg" | cut -f1) * 4 + 1024))
	free=$(df -k "$FAT" | awk 'NR == 2 { print $4 }')
	[ "${free:-0}" -gt "$need" ] || refuse "The card needs $need KB free, and has ${free:-?}."

	rm -rf "$STAGE"
	mkdir -p "$STAGE" && tar -xzf "$pkg" -C "$STAGE" || refuse "The package could not be unpacked."
	[ -f "$STAGE/games/cvs2/MANIFEST" ] || refuse "The package has no games/cvs2/MANIFEST."
	(cd "$STAGE" && sha256sum -c games/cvs2/MANIFEST > /dev/null 2>&1) ||
		refuse "The package is damaged (a file's SHA-256 differs): download it again."
	version=$(cat "$STAGE/games/cvs2/VERSION" 2> /dev/null)

	mkdir -p "$GAME/logs" "$GAME/roms/cvs2" "$GAME/disc"
	[ -f "$GAME/MANIFEST" ] && say "Updating $(cat "$GAME/VERSION" 2> /dev/null) to $version." || say "Installing $version."

	# each file put in place, the old one removed first (a rename over a file leaks space on exFAT)
	paths "$STAGE/games/cvs2/MANIFEST" > "$STAGE/new.txt"
	[ -f "$GAME/MANIFEST" ] && paths "$GAME/MANIFEST" > "$STAGE/old.txt"
	echo games/cvs2/MANIFEST >> "$STAGE/new.txt"
	while IFS= read -r p; do
		mkdir -p "$(dirname "$FAT/$p")" && rm -f "$FAT/$p" && mv "$STAGE/$p" "$FAT/$p" || fail "$p could not be written"
	done < "$STAGE/new.txt"
	# the files of the version before that this one doesn't have
	[ -f "$STAGE/old.txt" ] && grep -vxF -f "$STAGE/new.txt" "$STAGE/old.txt" | while IFS= read -r p; do
		rm -f "$FAT/$p" && say "Removed $p (not in this version)."
	done
	chmod +x "$FAT/MiSTer_CVS2" "$GAME/cvs2-pinedra" "$GAME/bin/cvs2-pinedra" "$FAT/Scripts/cvs2_setup.sh" \n		"$FAT/Scripts/cvs2_update.sh" 2> /dev/null
	# a Pinedra from before release 20261122 has its core by its old name: the entries load that one until it is updated
	if [ ! -f "$FAT/pinedra/config/Pinedra Collection.rbf" ] && [ -f "$FAT/pinedra/config/Pinedra Config.rbf" ]; then
		for m in "$FAT/_Other/CVS2 Arcade (Pinedra).mgl" "$FAT/_Other/CVS2 Arcade USA (Pinedra).mgl" \
			"$FAT/_Other/CVS2 Dreamcast (Pinedra).mgl"; do
			[ -f "$m" ] && sed -i 's|pinedra/config/Pinedra Collection<|pinedra/config/Pinedra Config<|' "$m"
		done
		say "The menu entries load Pinedra's core by its old name (Pinedra Config): after updating Pinedra, run this again."
	fi

	if has_section; then
		say "MiSTer.ini has [$SECTION] already."
	else
		ini_backup
		# after a blank line
		[ -f "$INI" ] && [ -n "$(tail -c 1 "$INI")" ] && echo >> "$INI"
		[ -f "$INI" ] && [ -n "$(tail -n 1 "$INI" | tr -d '\r \t')" ] && echo >> "$INI"
		printf '[%s]\nmain=MiSTer_CVS2\n' "$SECTION" >> "$INI" || fail "MiSTer.ini could not be written"
		say "[$SECTION] added to MiSTer.ini."
	fi
	rm -rf "$STAGE"
	sync

	echo
	# the US disc's entry, in a package whose game has it
	local us=""
	local also=""
	[ -f "$FAT/_Other/CVS2 Arcade USA (Pinedra).mgl" ] && us=1 also=" (or the US disc's gdl-0008.chd)"
	if [ -n "$us" ]; then
		say "Done: $version. In the menu: _Other, then \"CVS2 Arcade (Pinedra)\", \"CVS2 Arcade USA (Pinedra)\" or \"CVS2 Dreamcast (Pinedra)\"."
	else
		say "Done: $version. In the menu: _Other, then \"CVS2 Arcade (Pinedra)\" or \"CVS2 Dreamcast (Pinedra)\"."
	fi
	# where the game's launcher will find them: a USB drive or a network share, then the SD card
	local m d found_rom="" found_disc=""
	for m in /media/usb0 /media/usb1 /media/usb2 /media/usb3 /media/usb4 /media/usb5 /media/network "$FAT/cifs" "$FAT"; do
		d=$m/games/cvs2
		if [ -z "$found_rom" ] && lists "$d/roms/cvs2" '^(gdl-000(7a|8)\.chd|snkgd_sl(_0008)?\.bin)$'; then
			found_rom=$d/roms/cvs2
		fi
		if [ -z "$found_disc" ] && lists "$d/disc" '^1ST_READ\.BIN$|\.(chd|gdi|cue|iso)$'; then
			found_disc=$d/disc
		fi
	done
	if [ -n "$found_rom" ]; then
		say "Arcade: the GD-ROM is in $found_rom."
	else
		say "Arcade: put MAME's gdl-0007a.chd$also and cvs2gd.zip in games/cvs2/roms/cvs2, on the SD card, a USB drive or a network share."
	fi
	if [ -n "$found_disc" ]; then
		say "Dreamcast: the disc is in $found_disc."
	else
		say "Dreamcast: put the Japanese disc (an image, or its files) in games/cvs2/disc, on the SD card, a USB drive or a network share."
	fi
}

# is version $1 newer than release $2? A release candidate (1.0.0-rc1) comes just before its release
newer() {
	local a b i
	IFS=. read -r -a a <<< "${1%%-*}"
	IFS=. read -r -a b <<< "$2"
	for i in 0 1 2 3; do
		[ "$((10#0${a[i]:-0}))" -gt "$((10#0${b[i]:-0}))" ] && return 0
		[ "$((10#0${a[i]:-0}))" -lt "$((10#0${b[i]:-0}))" ] && return 1
	done
	return 1
}

# the latest release's package from GitHub, over HTTPS with the certificates checked, then its SHA-256
update() {
	local get tag name have
	get="curl -fsSL --connect-timeout 20 --max-time 900 --retry 2"
	[ -f /etc/ssl/certs/cacert.pem ] && get="$get --cacert /etc/ssl/certs/cacert.pem"
	say "Asking GitHub for the latest release..."
	tag=$($get -o /dev/null -w '%{url_effective}' "$REPO/releases/latest") ||
		refuse "GitHub could not be reached: check the MiSTer's network (and its clock, for the certificates)."
	tag=${tag##*/}
	echo "$tag" | grep -qE '^[0-9]+(\.[0-9]+){1,3}$' || refuse "GitHub's latest release ($tag) is not a version number."
	have=$(cat "$GAME/VERSION" 2> /dev/null)
	if [ "$have" = "$tag" ] && [ "${1:-}" != --force ]; then
		say "$tag is the latest release, and it is installed already."
		exit 0
	fi
	if echo "$have" | grep -qE '^[0-9]+(\.[0-9]+){1,3}(-rc[0-9]+)?$' && newer "$have" "$tag" && [ "${1:-}" != --force ]; then
		say "$have is installed, which is newer than the latest release ($tag)."
		exit 0
	fi
	say "Downloading $tag."
	name=cvs2-mister-$tag
	rm -rf "$DOWNLOAD" && mkdir -p "$DOWNLOAD" || refuse "$DOWNLOAD could not be made."
	$get -o "$DOWNLOAD/$name.tar.gz" "$REPO/releases/download/$tag/$name.tar.gz" &&
		$get -o "$DOWNLOAD/$name.sha256" "$REPO/releases/download/$tag/$name.sha256" ||
		refuse "The download failed: run this again."
	(cd "$DOWNLOAD" && grep -E " \*?$name\.tar\.gz\$" "$name.sha256" | sha256sum -c - > /dev/null 2>&1) ||
		refuse "The download is damaged (its SHA-256 differs): run this again."
	install "$DOWNLOAD/$name.tar.gz"
	rm -rf "$DOWNLOAD"
}

main() {
	echo "Capcom vs. SNK 2 for Pinedra GPU"
	echo
	if [ "${1:-}" = --uninstall ]; then
		uninstall
	elif [ "${1:-}" = --update ]; then
		update "${2:-}"
	else
		install "${1:-}"
	fi
}

# read whole before it runs: an update replaces this file
main "$@"; exit $?
