#!/bin/sh
set -eu
out=build/vxd/PALCOMP.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
sh windows/win31/vxd/build-markprobe.sh
python3 tools/pack_win31_marker.py build/vxd/PALMARK.386 "$out"
trap - EXIT
