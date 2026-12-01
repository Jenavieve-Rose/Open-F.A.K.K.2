#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - the soak (suite T8.4). Plays the campaign's levels in a
# loop in openfakk2, a minute each, the player running and turning without
# taking damage, for <minutes> (120 by default), and samples the game's
# resident memory once a minute. Fails if the game exits early, or if the
# median of the last 30 samples is more than 50 MB above the median of
# minutes 31 to 60 (by minute 30 every level of the loop has loaded once
# and the caches are full). Medians, because the heaviest level lifts the
# memory by up to 900 MB for its minute, and the loop is a little longer
# than 28 minutes (loading takes time), so the same minute of each pass
# lands on a different level.
#
#   FAKK2_DATA_DIR=<fakk folder> scripts/soak.sh [minutes] [openfakk2]
set -eu

minutes=${1:-120}
root=$(cd "$(dirname "$0")/.." && pwd)
game=${2:-$root/build/macos-ninja-release/openfakk2}
[ -x "$game" ] || game=$root/build/macos-ninja/openfakk2
[ -x "$game" ] || { echo "soak: openfakk2 not built"; exit 1; }
: "${FAKK2_DATA_DIR:?set FAKK2_DATA_DIR to the fakk folder}"

maps="training fakkhouse homes1 landersroost creeperpens homes2good towncenter_good under over shield
homes2evil otto towncenter_evil cliff1 cliff2 swamp1 swamp2 swamp3 gruff cemetery fog water blood
maf207 maf208 maf211 oracleway oracle"

# no "//" in the home path: the game's file system refuses such a path
tmp=${TMPDIR:-/tmp}
home=$(mktemp -d "${tmp%/}/fakk2-soak.XXXXXX")
mkdir -p "$home/fakk"
# One file a minute, each scheduling the next: the game holds at most 512
# waiting "after" commands, so two hours cannot be queued at once (an early
# version of this script lost its tail, quit included)
n=0
set -- $maps
count=$#
while [ "$n" -lt "$minutes" ]; do
    i=$((n % count + 1))
    eval "map=\${$i}"
    cfg=$home/fakk/soak$n.cfg
    {
        echo "map $map"
        echo "after 8000 script \$player nodamage"
        echo "after 8100 +forward"
        k=0
        while [ $k -lt 5 ]; do
            s=$((10000 + k * 10000))
            echo "after $s +right"
            echo "after $((s + 700)) -right"
            echo "after $((s + 5000)) +moveup"
            echo "after $((s + 5300)) -moveup"
            k=$((k + 1))
        done
        echo "after 59000 -forward"
        if [ $((n + 1)) -lt "$minutes" ]; then
            echo "after 60000 exec soak$((n + 1)).cfg"
        else
            echo "after 60000 quit"
        fi
    } > "$cfg"
    n=$((n + 1))
done

log=$home/soak.log
"$game" +set net_enabled 0 +set developer 1 +set fs_homepath "$home" +set r_fullscreen 0 \
    +set r_width 1280 +set r_height 720 +set config soak-none.cfg +set s_volume 0 +exec soak0.cfg \
    > "$log" 2>&1 &
pid=$!

samples=$home/rss.txt
: > "$samples"
minute=0
while kill -0 "$pid" 2>/dev/null; do
    sleep 60
    minute=$((minute + 1))
    rss=$(ps -o rss= -p "$pid" 2>/dev/null | tr -d ' ' || true)
    [ -n "$rss" ] || break
    echo "$minute $rss" >> "$samples"
    echo "soak: minute $minute rss $((rss / 1024)) MB"
done
status=0
wait "$pid" || status=$?
loads=$(grep -c "Server Initialization Complete" "$log" || true)
echo "soak: openfakk2 exited with $status after $minute minutes, $loads levels loaded"
if [ "$status" -ne 0 ] || [ "$minute" -lt "$minutes" ] || [ "$loads" -lt $((minutes - 1)) ]; then
    tail -40 "$log"
    exit 1
fi
median() { awk -v a="$1" -v b="$2" '$1 >= a && $1 <= b { print $2 }' "$samples" | sort -n |
    awk '{ v[NR] = $1 } END { if (NR) print v[int((NR + 1) / 2)]; else print 0 }'; }
if [ "$minute" -ge 90 ]; then
    first=$(median 31 60)
    final=$(median $((minute - 29)) "$minute")
    growth=$(((final - first) / 1024))
    echo "soak: median minutes 31-60 $((first / 1024)) MB, last 30 minutes $((final / 1024)) MB, growth $growth MB"
    [ "$growth" -le 50 ] || { echo "soak: memory grew by more than 50 MB"; exit 1; }
fi
rm -rf "$home"
echo "soak: passed"
