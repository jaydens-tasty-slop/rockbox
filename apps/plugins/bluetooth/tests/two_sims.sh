#!/bin/bash
# Run a plugin in two simulators that can find each other, with scripted keys
# and touches (simkeys.c), and put their screenshots side by side.
#   two_sims.sh PLUGIN OUTDIR SIM1 'SCRIPT1' SIM2 'SCRIPT2' [SECONDS]
# PLUGIN: under .rockbox/rocks, e.g. bluetooth/btpong.rock. SIM: a build
# folder (configure --type=s --sdl-threads, AUTOROCK defined empty, installed).
# ROCKBOX_LINK_* go to both; LOSE1=MS breaks the first one's links.
# RECORD=1 writes what each plays to OUTDIR/player1/sound.raw (simsound.c).
# Writes OUTDIR/1.png, 2.png (all shots of each) and 1.log, 2.log.
here=$(cd "$(dirname "$0")" && pwd)
plugin=$1; mkdir -p "$2"; out=$(cd "$2" && pwd); seconds=${7:-60}
[ "$out/simkeys.so" -nt "$here/simkeys.c" ] ||
    gcc -shared -fPIC -O2 $(sdl2-config --cflags) "$here/simkeys.c" \
        -o "$out/simkeys.so" -ldl || exit 1
preload=$out/simkeys.so
if [ "${RECORD:-}" ]; then
    gcc -shared -fPIC -O2 $(sdl2-config --cflags) "$here/simsound.c" \
        -o "$out/simsound.so" -lpthread || exit 1
    preload=$preload:$out/simsound.so
fi
export ROCKBOX_LINK_DIR=$out/link
mkdir -p "$ROCKBOX_LINK_DIR"

play() {    # number simulator script
    local place=$out/player$1 sim built
    sim=$(cd "$2" && pwd); mkdir -p "$place"
    # each has a card of its own: settings and screenshots
    cp -r --reflink=auto --update "$sim/simdisk" "$sim/rockboxui" "$place/"
    built=$place/simdisk/.rockbox/rocks
    cp "$built/$plugin" "$built/apps/autostart.rock"
    find "$place/simdisk" -maxdepth 1 -name 'dump*.bmp' -delete
    (cd "$place" && SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
        ROCKBOX_LINK_NAME="Player $1" SIMKEYS="$3 q" \
        LD_PRELOAD="$preload" \
        timeout -k 5 "$seconds" ./rockboxui > "$out/$1.log" 2>&1)
    echo "player $1: exit $?, $(ls "$place"/simdisk/dump*.bmp 2>/dev/null | wc -l) shots"
    magick montage "$place"/simdisk/dump*.bmp -tile 6x -geometry +4+4 \
        -background '#888' "$out/$1.png"
}
(export ROCKBOX_LINK_LOSE=${LOSE1:-}; play 1 "$3" "$4") &
play 2 "$5" "$6" &
wait
