#!/bin/sh
set -eu
out=build/vxd/PALQ32.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
sh windows/win31/vxd/build-queryprobe.sh
python3 tools/pack_win31_marker.py --query build/vxd/PALQUERY.386 "$out"
trap - EXIT
