#!/bin/sh
# Renders every icon in full size into assets/icons (Git Bash; about half an hour on six threads).
# usage: render_all.sh [items...]     (render.exe: build.bat; PY: the Python to use, THREADS: 6)
# The Death Knell keeps the finish it was made with; the others have the one of 2026-12-23 (finish.py's options below).
cd "$(dirname "$0")/../.." || exit 1
PY=${PY:-python}
OUT=build/item_icons
[ $# -eq 0 ] && set -- hearth_bell pilgrims_lantern baleful_eye_orb vesper_crystal death_knell vigil_soapstone ominous_tome crimson_blossom bloody_mary
mkdir -p assets/icons $OUT
# The bell's and the lantern's fire: a flow of hot gas each (flame.py), the same at every run.
[ -f $OUT/flame_lick.raw ] || "$PY" tools/item_icons/flame.py lick $OUT/flame_lick.raw --n 384 --steps 200 --seed 2 || exit 1
[ -f $OUT/flame_soul.raw ] || "$PY" tools/item_icons/flame.py soul $OUT/flame_soul.raw --n 384 --steps 260 --seed 2 || exit 1
for i in "$@"; do
    N=48
    F="--clarity 0.22 --edge 0.45 --reach 1 --sat 0.82 --grit 0.20"
    case $i in
        death_knell) N=36; F= ;;
        baleful_eye_orb) F="--clarity 0.22 --edge 0.45 --reach 1 --sat 0.88 --grit 0.16 --exposure 1.75" ;;
        vesper_crystal|vigil_soapstone|ominous_tome) F="--clarity 0.22 --edge 0.45 --reach 1 --sat 0.82 --grit 0.12" ;;
    esac
    $OUT/render.exe "$i" "$OUT/$i.raw" 512 "$N" "${THREADS:-6}" || exit 1
    "$PY" tools/item_icons/finish.py "$OUT/$i.raw" "assets/icons/$i.png" $F || exit 1
    echo "$i done"
done
