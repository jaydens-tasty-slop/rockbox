#!/bin/sh
# Lay out built plugins as on the SD card: OUT/.rockbox/rocks/<category>/
# (the folder apps/plugins/viewers.config opens it from, else the one in
# CATEGORIES, as tools/buildzip.pl), OUT/.rockbox/viewers.config
# for the plugins that exist and their licence texts in OUT/.rockbox/licenses/,
# Rockbox's own in OUT/.rockbox/docs/ (System > Legal Notices opens them).
# A plugin that is too large for the player is left out, with a warning if
# tools/yp3/too-large knows it; another one that is missing is an error.
#   tools/yp3/rocks.sh BUILD_DIR OUT_DIR
# BUILD_DIR is a build of this source tree.
set -e
[ $# -eq 2 ] || { echo "usage: $0 BUILD_DIR OUT_DIR" >&2; exit 2; }
RB=$(cd "$(dirname "$0")/../.." && pwd)
B=$(realpath "$1")
OUT=$(realpath -m "$2")
SRC=$RB/apps/plugins
rm -rf "$OUT/.rockbox/rocks" "$OUT/.rockbox/licenses"
# viewers.config has #ifs on the build's config
VIEWERS=$(gcc $(sed -n 's/^export TARGET=//p' "$B/Makefile") -I"$B" \
    -I"$RB/firmware/export" -E -P -include config.h - < "$SRC/viewers.config")
# The linker has written a map for each plugin, also for one that didn't fit.
built=$(find "$B/apps/plugins" -name '*.rock' -o -name '*.ovl' |
        sed 's|.*/||; s|\.[^.]*$||; s|^sgt-||' | sort -u)
missing=$(find "$B/apps/plugins" -name '*.map' | sed 's|.*/||; s|\.map$||' |
          sort -u | grep -vxF "$built") || true
target=$(sed -n 's/^export MODELNAME=//p' "$B/Makefile")
for n in $missing; do
    if grep -q "^$target $n$" "$RB/tools/yp3/too-large"; then
        echo "rocks.sh: $n is left out: too large, as known" >&2
    else
        echo "rocks.sh: $n is missing, and not in tools/yp3/too-large" >&2
        exit 1
    fi
done
# A game whose card data couldn't be made (pokitto.make) has no stamp
nodata=
for f in "$B"/apps/plugins/pokitto/pokitto_*.rock; do
    [ -f "$f" ] || continue
    n=$(basename "$f" .rock); n=${n#pokitto_}
    [ -f "$B/apps/plugins/pokitto/$n-data.stamp" ] || nodata="$nodata $n"
done
if [ -n "$nodata" ]; then
    echo "rocks.sh: Pokitto games without their music, pictures or levels:$nodata" >&2
    echo "rocks.sh: fetch them, then make again: sh $SRC/pokitto/tools/fetch_upstream.sh [POKITTO_UPSTREAM]" >&2
    exit 1
fi
# Overlays: only the image viewer's decoders (they load into the plugin's
# own buffer); rockbox apps/plugins/SOURCES drops the other loader stubs.
for f in $(find "$B/apps/plugins" -name '*.rock' -o -path '*/imageviewer/*.ovl'); do
    n=$(basename "$f"); base=${n%.*}
    case "$base" in
        sgt-*) dir=games/sgt_puzzles ;;
        *) dir=$(echo "$VIEWERS" | sed -n "s|^[^,]*,\(.*\)/$base,.*|\1|p" | head -1)
           [ -n "$dir" ] || dir=$(sed -n "s/^$base,//p" "$SRC/CATEGORIES" | head -1) ;;
    esac
    [ -n "$dir" ] || dir=apps
    mkdir -p "$OUT/.rockbox/rocks/$dir"
    cp "$f" "$OUT/.rockbox/rocks/$dir/"
done
# Level sets next to their games, as tools/buildzip.pl does.
for lv in sokoban snake2; do
    [ -f "$OUT/.rockbox/rocks/games/$lv.rock" ] && cp "$SRC/$lv.levels" "$OUT/.rockbox/rocks/games/"
done
[ -f "$OUT/.rockbox/rocks/demos/rock88.rock" ] && cp "$SRC/rock88.r88" "$OUT/.rockbox/rocks/demos/"
# Plugin subdirs list extra card files (licenses, game data) in CARDFILES:
# "<source> <destination under .rockbox/rocks>" per line; a source with a
# build/ prefix is a generated file in the build dir. Only for built dirs,
# or, with a third field naming a single-file plugin, when its .rock built.
for cf in "$SRC"/*/CARDFILES; do
    [ -f "$cf" ] || continue
    d=$(dirname "$cf"); name=$(basename "$d")
    built=$(find "$B/apps/plugins/$name" -name '*.rock' 2>/dev/null | head -1)
    grep -v '^#' "$cf" | while read -r from to rock; do
        [ -n "$from" ] || continue
        if [ -n "$rock" ]; then
            [ -f "$B/apps/plugins/$rock.rock" ] || continue
        else
            [ -n "$built" ] || continue
        fi
        case "$from" in
            build/*) from=$B/apps/plugins/$name/${from#build/} ;;
            *) from=$d/$from ;;
        esac
        to=$OUT/.rockbox/rocks/$to
        if [ -d "$from" ]; then          # a directory's contents merge into $to
            mkdir -p "$to"
            cp -r "$from/." "$to"
        elif [ -f "$from" ]; then
            mkdir -p "$(dirname "$to")"
            cp "$from" "$to"
        else
            echo "rocks.sh: $name: missing card file $from" >&2
        fi
    done
done
# Licence texts move to .rockbox/licenses/ (same paths): among the plugins a
# folder holding only them shows as an empty one. Drop folders left empty.
(cd "$OUT/.rockbox/rocks" || { echo "rocks.sh: no plugins in $B" >&2; exit 1; }
 find . -type f \( -iname 'licen[cs]e*' -o -iname 'notice*' -o -iname 'copying*' \
     -o -iname '*-by-*.txt' \) | while read -r f; do
    mkdir -p "$OUT/.rockbox/licenses/$(dirname "$f")"
    mv "$f" "$OUT/.rockbox/licenses/$f"
 done
 find . -mindepth 1 -type d -empty -delete)
# Rockbox's licence texts, as tools/buildzip.pl names them
mkdir -p "$OUT/.rockbox/docs"
for doc in COPYING LICENSES; do
    cp "$RB/docs/$doc" "$OUT/.rockbox/docs/$doc.txt"
done
# Where the source is, as the GPL asks
cat > "$OUT/.rockbox/docs/SOURCE.txt" <<EOF
The source code of this Rockbox and its plugins: https://github.com/jaydens-tasty-slop/rockbox (the commit: the Version line of /.rockbox/rockbox-info.txt, up to the dash).
EOF
# viewers.config: the lines whose plugin was built
echo "$VIEWERS" | while IFS= read -r line; do
    p=$(echo "$line" | cut -d, -f2)
    # an if: the last line's plugin missing would end the script (set -e)
    if [ -f "$OUT/.rockbox/rocks/$p.rock" ]; then echo "$line"; fi
done > "$OUT/.rockbox/viewers.config"
echo "$(find "$OUT/.rockbox/rocks" -name '*.rock' | wc -l) plugins, $(du -sh "$OUT/.rockbox/rocks" | cut -f1) in $OUT/.rockbox/rocks;" \
     "$(find "$OUT/.rockbox/licenses" -type f 2>/dev/null | wc -l) licence texts in $OUT/.rockbox/licenses"
