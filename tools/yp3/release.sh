#!/bin/sh
# Build the YP3 release from this source tree and package it for the
# rockslop flasher (https://github.com/jaydens-tasty-slop/rockslop).
#   tools/yp3/release.sh VERSION OUTDIR
# Writes OUTDIR/rockbox-yp3-VERSION.tar.xz and its .sha256: the firmware and
# its XIP codecs for flash, and the SD card tree; and beside it the firmware's
# link map, rockbox-yp3-VERSION.map.xz, which names the addresses of a crash
# screen. OUTDIR/build is the build
# (every plugin; a few big ones do not fit and are left out), OUTDIR/card
# the card tree: Rockbox's own (make fulltar: codecs, fonts, icons, langs,
# cabbiev2), the plugins with their card files and licences (rocks.sh), the
# themes and RockGPT's models. The core, codecs and plugins come from one
# build, so they share a module ID.
#
# PLAYER=yp3access builds the YP3 family's accessible build (spoken menus, a
# one-bit screen), rockbox-yp3access-VERSION.tar.xz: the same boards and
# flash, no themes or RockGPT (both need colour), and the English voice file,
# which this makes with espeak-ng (required then).
#
# PLAYER=ts17 builds the TS17's instead, rockbox-ts17-VERSION.tar.xz: the
# firmware for flash (its codecs load from the card), every plugin (one that
# fails fails the build), and the same card tree with its own themes.
#
# PLAYER=ts28 builds the TS28's, as the TS17's, rockbox-ts28-VERSION.tar.xz,
# with its touch themes, the config's DEFAULT_THEME among them.
#
# PLAYER=yp3t28m builds the YP3-T28M's (the YP3's SoC on a 240x320 touch
# board), as the YP3's (its codecs in flash, plugins too big for its
# buffer left out), rockbox-yp3t28m-VERSION.tar.xz.
#
# PLAYER=yp4, m7 or d30 builds an SL6806 player's, rockbox-PLAYER-VERSION.tar.xz:
# firmware and codecs as one image for its FIRM partition, the plugins and
# codecs that fit (the others are listed), its themes, and the English voice
# file (made with espeak-ng, required then).
#
# Fetched, and kept in YP3_CACHE: the Arm GNU toolchain (pinned by sha256)
# and the Pokitto games' upstream repositories at pinned commits
# (apps/plugins/pokitto/tools/fetch_upstream.sh), for their card data.
#
# Environment:
#   PLAYER      yp3 (default), yp3access, ts17, ts28, yp3t28m, yp4, m7 or d30
#   MKPKG       rockslop's packaging/mkpkg.py (required)
#   YP3_ASSETS  what is not built from source (required, but by yp3access): a directory, or
#               the http(s)/file URL of a .tar.xz of one, holding
#                 themes/.rockbox/    the YP3's staged 128x160 themes
#                                     (skins, fonts, icons, licences) for
#                                     the card
#                 themes-ts17/.rockbox/  the TS17's
#                 themes-ts28/.rockbox/  the TS28's touch themes
#                 themes-yp3t28m/.rockbox/  the YP3-T28M's (cabbiev3 lite)
#                 themes-yp4, themes-m7, themes-d30, the same
#                 rockgpt-C2-3k.llm   RockGPT's model
#                 draft-D0kd.llm      and its draft model
#               Such a tarball, reproducibly:
#                 tar --format=gnu --sort=name --mtime=@0 --owner=0 \
#                     --group=0 --numeric-owner --mode=u=rwX,go=rX -C DIR \
#                     -cf - themes themes-ts17 themes-ts28 themes-yp3t28m \
#                     rockgpt-C2-3k.llm \
#                     draft-D0kd.llm | xz -9e -T1
#               (-T1: xz 5.6 and later compress in threads by default,
#               which makes another stream)
#   YP3_ASSETS_SHA256  the tarball's sha256 (required with a URL)
#   YP3_CACHE   download cache (default OUTDIR/cache)
#   JOBS        parallel make jobs (default: the CPUs, at most 10)
#   SOURCE_DATE_EPOCH  the build date (default: the commit's)
# The build reaches this tree through a short symlink, YP3_SRC_LINK
# (default /tmp/yp3-src): from a long path the dependency step overflows
# the kernel's limit on one shell argument. One build at a time per link.
set -e
die() { echo "release.sh: $*" >&2; exit 1; }
[ $# -eq 2 ] || die "usage: $0 VERSION OUTDIR"
VERSION=$1
case "$VERSION" in
    *[!A-Za-z0-9._+-]*|"") die "bad version '$VERSION'" ;;
esac
PLAYER=${PLAYER:-yp3}
case "$PLAYER" in
    yp3|yp3t28m|yp3access) RAM=1 ;;
    ts17|ts28) RAM=4 ;;
    yp4|m7|d30) RAM=1 ;;
    *) die "PLAYER is yp3, yp3access, ts17, ts28, yp3t28m, yp4, m7 or d30, not '$PLAYER'" ;;
esac
# a card with the English voice file, and codecs run from flash
VOICE=; XIP=
case "$PLAYER" in yp3access|yp4|m7|d30) VOICE=1 ;; esac
case "$PLAYER" in yp3*|yp4|m7|d30) XIP=1 ;; esac
[ -z "$VOICE" ] || command -v espeak-ng >/dev/null || die "the voice file needs espeak-ng"
# a touch player: --usb-reload (below)
TOUCH=
case "$PLAYER" in ts28|yp3t28m) TOUCH=1 ;; esac
TREE=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(realpath -m "$2")
CACHE=$(realpath -m "${YP3_CACHE:-$OUT/cache}")
[ -f "${MKPKG:-}" ] || die "set MKPKG to rockslop's packaging/mkpkg.py"
MKPKG=$(realpath "$MKPKG")
[ "$PLAYER" = yp3access ] || [ -n "${YP3_ASSETS:-}" ] || die "set YP3_ASSETS (see $0)"
JOBS=${JOBS:-$(nproc)}; [ "$JOBS" -gt 10 ] && JOBS=10
if [ -z "${SOURCE_DATE_EPOCH:-}" ]; then
    SOURCE_DATE_EPOCH=$(git -C "$TREE" log -1 --format=%ct 2>/dev/null || date +%s)
fi
export SOURCE_DATE_EPOCH

TC_NAME=gcc-arm-none-eabi-10.3-2021.10
TC_FILE=$TC_NAME-x86_64-linux.tar.bz2
TC_URL=https://developer.arm.com/-/media/Files/downloads/gnu-rm/10.3-2021.10/$TC_FILE
TC_SHA256=97dbb4f019ad1650b732faffcc881689cedc14e2b7ee863d390e0a41ef16c9a3

# fetch URL FILE SHA256: download unless FILE already has that hash
fetch() {
    if [ -f "$2" ] && echo "$3  $2" | sha256sum -c --status; then
        return
    fi
    mkdir -p "$(dirname "$2")"
    curl -fsSL --retry 3 -o "$2.part" "$1"
    echo "$3  $2.part" | sha256sum -c --status || die "$1: sha256 mismatch"
    mv "$2.part" "$2"
}

TCDIR=$CACHE/toolchain/$TC_NAME
fetch "$TC_URL" "$CACHE/toolchain/$TC_FILE" "$TC_SHA256"
if [ ! -x "$TCDIR/bin/arm-none-eabi-gcc" ]; then
    rm -rf "$TCDIR" "$CACHE/toolchain/x"
    mkdir -p "$CACHE/toolchain/x"
    tar -xjf "$CACHE/toolchain/$TC_FILE" -C "$CACHE/toolchain/x"
    mv "$CACHE/toolchain/x/$TC_NAME" "$TCDIR"
    rmdir "$CACHE/toolchain/x"
fi
export PATH="$TCDIR/bin:$PATH"   # for package.py

sh "$TREE/apps/plugins/pokitto/tools/fetch_upstream.sh" "$CACHE/pokitto" >/dev/null

if [ "$PLAYER" != yp3access ]; then   # it takes none of the assets
case "$YP3_ASSETS" in
    http://*|https://*|file://*)
        [ -n "${YP3_ASSETS_SHA256:-}" ] || die "set YP3_ASSETS_SHA256 for $YP3_ASSETS"
        fetch "$YP3_ASSETS" "$OUT/assets.tar.xz" "$YP3_ASSETS_SHA256"
        rm -rf "$OUT/assets"
        mkdir -p "$OUT/assets"
        tar -xJf "$OUT/assets.tar.xz" -C "$OUT/assets"
        A=$OUT/assets ;;
    *)  A=$(realpath "$YP3_ASSETS") ;;
esac
THEMES=themes/.rockbox; [ "$PLAYER" = yp3 ] || THEMES=themes-$PLAYER/.rockbox
for f in $THEMES rockgpt-C2-3k.llm draft-D0kd.llm; do
    [ -e "$A/$f" ] || die "assets: no $A/$f"
done
fi

SRC=${YP3_SRC_LINK:-/tmp/yp3-src}
[ ! -e "$SRC" ] || [ -L "$SRC" ] || die "$SRC is not a symlink"
ln -sfn "$TREE" "$SRC"
B=$OUT/build
C=$OUT/card
LOG=$OUT/build.log
mkdir -p "$B"
cd "$B"
[ -f Makefile ] || "$SRC/tools/configure" --no-ccache --compiler-prefix="$TCDIR/bin/arm-none-eabi-" \
    --target="$PLAYER" --ram=$RAM --rbdir=/.rockbox --type=N >/dev/null
SWITCH=$(echo "$PLAYER" | tr a-z A-Z)
CONFIG=$SRC/firmware/export/config/$PLAYER.h
# the YP3-T28M and the accessible build are the yp3 target's code: its
# switch and its config (which theirs include)
case "$PLAYER" in yp3*) SWITCH=YP3; CONFIG=$SRC/firmware/export/config/yp3.h ;;
    # the SL6801's drivers, and one config for the three
    yp4|m7|d30) SWITCH=YP3; CONFIG=$SRC/firmware/export/config/sl6806.h ;;
esac
DEFINES=-D${SWITCH}_RECOVERY_WATCHDOG
mk() {
    make EXTRA_DEFINES="$DEFINES" POKITTO_UPSTREAM="$CACHE/pokitto" "$@"
}
# make does not track EXTRA_DEFINES: one set per OUTDIR
[ ! -f .defines ] || [ "$(cat .defines)" = "$DEFINES" ] ||
    die "$B was built with $(cat .defines), not $DEFINES: a new OUTDIR"
printf '%s' "$DEFINES" > .defines
# Generated headers first: in a parallel build some apps/ objects can
# compile before lang.h exists.
mk "$B/lang_enum.h" > "$LOG" 2>&1 || true
if [ -n "$XIP" ]; then
    mk -j"$JOBS" "$B/rockbox.elf" "$B/lib/rbcodec/codecs/xip/codecs.flash" >> "$LOG" 2>&1 ||
        { tail -30 "$LOG"; die "build failed (log: $LOG)"; }
    # -k: a few big plugins (duke3d, ...) do not fit the plugin buffer
    mk -k -j"$JOBS" >> "$LOG" 2>&1 || true
    # Expected: those plugins, and the scrambled image (the firmware is
    # placed in flash by package.py instead)
    echo "not built:" $(sed -n 's/^make: \*\*\* \[.*\/\([^/]*\)\] Error.*/\1/p' "$LOG")
else
    mk -j"$JOBS" >> "$LOG" 2>&1 || { tail -30 "$LOG"; die "build failed (log: $LOG)"; }
fi
# without it a build has no way back from a hang, and nothing else shows it
arm-none-eabi-nm "$B/rockbox.elf" > "$OUT/symbols.txt"
[ $SWITCH != YP3 ] || grep -q " yp[34]_early_recovery_arm" "$OUT/symbols.txt" ||
    die "no recovery watchdog in the core ($DEFINES)"
# rockbox-info.txt, which fulltar puts in the card's .rockbox (with the
# language slot's ids for the flasher): its rule wants the scrambled image,
# which the YP3 build never makes
mk -o "$B/$(sed -n 's/^export BINARY=//p' Makefile)" "$B/rockbox-info.txt" >> "$LOG" 2>&1 ||
    { tail -30 "$LOG"; die "rockbox-info.txt failed"; }
mk NODEPS=1 fulltar >> "$LOG" 2>&1 || { tail -30 "$LOG"; die "fulltar failed"; }

rm -rf "$C"
mkdir -p "$C"
tar -xf rockbox-full.tar -C "$C"
rm -f "$C/.rockbox/rockbox.$PLAYER"   # the firmware goes to flash, not the card
rm -r "$C/.rockbox/debug"             # the link map goes beside the package
[ -f "$C/.rockbox/rockbox-info.txt" ] || die "the card tree has no .rockbox/rockbox-info.txt"
# genlang can end without an error and leave a language without texts. What a
# translation lacks is there in English, so each has as many strings (bytes 4
# and 5 of the file) as English.
strings() {
    od -An -j4 -N2 -tu1 "$C/.rockbox/langs/$1.lng" 2>/dev/null |
        awk '{ n = $1 * 256 + $2 } END { print n + 0 }'
}
WANT=$(strings english)
[ "$WANT" -gt 0 ] || die "english.lng has no strings"
for l in $(sed -n 's/^\([a-z-]*\)\.lang.*/\1/p' "$SRC/apps/lang/SOURCES"); do
    [ "$(strings "$l")" = "$WANT" ] ||
        die "language $l: $(strings "$l") strings, English has $WANT"
done
# The plugins' texts, one file for each language they are in. The accessible
# build has the plugins without them
[ "$PLAYER" = yp3access ] || for l in "$SRC"/apps/plugins/lib/ui/lang/*.lang; do
    l=$(basename "$l" .lang)
    [ "$l" = english ] || [ -s "$C/.rockbox/langs/$l.apps" ] ||
        die "the card tree has no .rockbox/langs/$l.apps"
done
# buildzip.pl hides this font's errors
! grep -q "^#define HAVE_FONT_FALLBACK" "$CONFIG" || [ -s "$C/.rockbox/fallback.fnt" ] ||
    die "the card tree has no .rockbox/fallback.fnt"
"$SRC/tools/yp3/rocks.sh" "$B" "$C"
# rocks.sh lays .rockbox/rocks out afresh: the plugin data Rockbox's own
# packaging adds (disktidy.config, Lua libraries, Picross puzzles...) again
tar -xf rockbox-full.tar -C "$C" --skip-old-files --exclude='*.rock' --exclude='*.ovl' \
    .rockbox/rocks
if [ -n "$VOICE" ]; then
    # The voice file: a build of its own (configure's type "V"), with the
    # strings and target id of this one
    V=$OUT/voice
    mkdir -p "$V"
    cd "$V"
    [ -f Makefile ] || "$SRC/tools/configure" --no-ccache \
        --compiler-prefix="$TCDIR/bin/arm-none-eabi-" --target="$PLAYER" --ram=$RAM \
        --rbdir=/.rockbox --type=AV --tts=e --language=english --ttsopts= \
        < /dev/null >/dev/null
    make voice >> "$LOG" 2>&1 || { tail -30 "$LOG"; die "the voice file failed"; }
    cp english.voice InvalidVoice_english.talk "$C/.rockbox/langs/"
    cd "$B"
    python3 "$SRC/tools/voice_ids.py" "$C/.rockbox/langs/english.voice" "$B/lang_enum.h" ||
        die "the voice file doesn't belong to this build"
fi
if [ "$PLAYER" != yp3access ]; then
    cp -r "$A/$THEMES/." "$C/.rockbox/"
    # a first boot loads the config's DEFAULT_THEME (settings.c): it must be
    # there. The build's own config says whether it has one, whichever
    # header and #if set it (as rocks.sh reads viewers.config)
    def=$(printf '#include "config.h"\nDEFAULT_THEME\n' |
        gcc $(sed -n 's/^export TARGET=//p' "$B/Makefile") -I"$B" \
            -I"$SRC/firmware/export" -E -P - | tail -1)
    case "$def" in \"*\") def=${def#\"}; def=${def%\"} ;; *) def= ;; esac
    [ -z "$def" ] || [ -f "$C/.rockbox/themes/$def.cfg" ] ||
        die "DEFAULT_THEME $def: no themes/$def.cfg in $THEMES"
    cp "$A/rockgpt-C2-3k.llm" "$C/.rockbox/rocks/apps/rockgpt.llm"
    cp "$A/draft-D0kd.llm" "$C/.rockbox/rocks/apps/rockgpt-draft.llm"
fi
echo "module ID $(sed 's/.*= //; s/;//' module_build_id.lds); card tree $(du -sh "$C/.rockbox" | cut -f1)," \
     "$(find "$C/.rockbox/rocks" -name '*.rock' | wc -l) plugins," \
     "$(ls "$C/.rockbox/themes" | wc -l) themes"

NAME=rockbox-$PLAYER-$VERSION
PKG=$NAME.tar.xz
# without the folders of the machine that built it
sed "s#$TCDIR#toolchain#g; s#$B#build#g; s#$SRC/##g; s#$TREE/##g" "$B/rockbox.map" |
    xz -9e -T1 > "$OUT/$NAME.map.xz"
# --usb-reload: a touch player's build loads config.cfg again when USB lets go
set --
[ -z "$TOUCH" ] || ! grep -q '^#define HAVE_USB_SETTINGS_RELOAD' "$CONFIG" || set -- --usb-reload
if [ "$PLAYER" = yp3 ]; then
    python3 "$MKPKG" yp3 --placer "$SRC/tools/yp3/package.py" --elf "$B/rockbox.elf" \
        --codecs "$B/lib/rbcodec/codecs/xip/codecs.flash" --card "$C" \
        --version "$VERSION" --title "Rockbox for the YP3, YP3-S, YP3-A, YP3-V and YP3-C" \
        --boards yp3,yp3-s,yp3-a,yp3-v,yp3-c -o "$OUT/$PKG"
elif [ "$PLAYER" = yp3access ]; then
    # --reset: a colour theme's settings, dropped from a card that had one
    python3 "$MKPKG" yp3 --placer "$SRC/tools/yp3/package.py" --elf "$B/rockbox.elf" \
        --codecs "$B/lib/rbcodec/codecs/xip/codecs.flash" --card "$C" \
        --flavour accessible --usb-reload --reset "wps,sbs,fms,font,\
foreground color,background color,line selector start color,\
line selector end color,line selector text color,filetype colours,\
backdrop,iconset,viewers iconset,ui viewport" \
        --version "$VERSION" --title "Rockbox with spoken menus for the YP3, YP3-S, YP3-A, YP3-V and YP3-C" \
        --boards yp3,yp3-s,yp3-a,yp3-v,yp3-c -o "$OUT/$PKG"
elif [ "$PLAYER" = yp3t28m ]; then
    python3 "$MKPKG" yp3 --placer "$SRC/tools/yp3/package.py" --elf "$B/rockbox.elf" \
        --codecs "$B/lib/rbcodec/codecs/xip/codecs.flash" --card "$C" "$@" \
        --version "$VERSION" --title "Rockbox for the YP3-T28M" \
        --boards yp3-t28m -o "$OUT/$PKG"
elif [ -n "$XIP" ]; then
    python3 "$SRC/tools/yp3/package.py" --board "$PLAYER" "$B/rockbox.elf" "$OUT/firm.bin" \
        "$B/lib/rbcodec/codecs/xip/codecs.flash"
    python3 "$MKPKG" "$PLAYER" --bin "$OUT/firm.bin" --card "$C" \
        --version "$VERSION" --title "Rockbox for the $(echo "$PLAYER" | tr a-z A-Z)" \
        --boards "$PLAYER" -o "$OUT/$PKG"
elif [ "$PLAYER" = ts17 ]; then
    # mkpkg checks the image starts with the pinned rescue stub and leaves
    # it out: rockslop writes its own copy once
    python3 "$MKPKG" ts17 --elf "$B/rockbox.elf" --card "$C" \
        --version "$VERSION" --title "Rockbox for the TS17" -o "$OUT/$PKG"
else
    # a touch player, as the TS17
    python3 "$MKPKG" "$PLAYER" --elf "$B/rockbox.elf" --card "$C" "$@" \
        --version "$VERSION" --title "Rockbox for the TS28" -o "$OUT/$PKG"
fi
cd "$OUT"
sha256sum "$PKG" > "$PKG.sha256"
cat "$PKG.sha256"
