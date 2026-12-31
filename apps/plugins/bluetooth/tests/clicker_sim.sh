#!/bin/bash
# The clicker in a simulator, paired with a virtual computer (arb bt-peer
# host), with scripted keys (simkeys.c).
#   clicker_sim.sh OUTDIR SIM 'SCRIPT' PORT [SECONDS]
# ARB: the command that runs arb. Prints what arrived at the computer; its
# RESULT line is about another test, whose keys it expects. Writes OUTDIR/
# shots.png, sim.log and peer/.
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1/card"; out=$(cd "$1" && pwd); sim=$(cd "$2" && pwd)
port=$4; seconds=${5:-60}
[ "$out/simkeys.so" -nt "$here/simkeys.c" ] ||
    gcc -shared -fPIC -O2 $(sdl2-config --cflags) "$here/simkeys.c" \
        -o "$out/simkeys.so" -ldl || exit 1
cp -r --reflink=auto --update "$sim/simdisk" "$sim/rockboxui" "$out/card/"
mkdir -p "$out/card/simdisk/.rockbox/rocks/apps"
cp "$sim/apps/plugins/bluetooth/clicker.rock" \
    "$out/card/simdisk/.rockbox/rocks/apps/autostart.rock"
find "$out/card/simdisk" -maxdepth 1 -name 'dump*.bmp' -delete
# not paired yet: a player that knows the computer connects before that has
# asked what it is, and its reports are then refused
rm -f "$out/card/simdisk/.rockbox/bluetooth.dat" "$out/peer/keys.json"
${ARB:-arb} bt-peer host --hci "127.0.0.1:$port" --timeout "$seconds" \
    $PEER_OPTIONS --out "$out/peer" > "$out/peer.log" 2>&1 &
peer=$!
sleep 4
(cd "$out/card" && SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
    ROCKBOX_BT_HCI=127.0.0.1:$port SIMKEYS="$3 q" LD_PRELOAD="$out/simkeys.so" \
    timeout -k 5 "$seconds" ./rockboxui > "$out/sim.log" 2>&1)
echo "simulator: exit $?"
wait $peer
grep -hE "keys \[|RESULT|not done" "$out/peer.log" "$out"/peer/peer.log | sort -u
magick montage "$out"/card/simdisk/dump*.bmp -tile 6x -geometry +4+4 \
    -background '#888' "$out/shots.png"
