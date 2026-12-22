#!/bin/sh
# Renders every icon in full size into assets/icons (Git Bash; about 25 minutes on four threads).
# usage: render_all.sh [samples 36] [items...]
cd "$(dirname "$0")/../.." || exit 1
PY=${PY:-python}
N=${1:-36}
[ $# -gt 0 ] && shift
[ $# -eq 0 ] && set -- hearth_bell pilgrims_chime baleful_tocsin vesper_bell death_knell vigil_soapstone ominous_tome crimson_blossom bloody_mary
mkdir -p assets/icons
for i in "$@"; do
    build/item_icons/render.exe "$i" "build/item_icons/$i.raw" 512 "$N" "${THREADS:-4}" || exit 1
    "$PY" tools/item_icons/finish.py "build/item_icons/$i.raw" "assets/icons/$i.png" || exit 1
    echo "$i done"
done
