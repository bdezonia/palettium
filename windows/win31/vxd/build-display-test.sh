#!/bin/sh
set -eu
mkdir -p build/vxd build/dos
src=windows/win31/vxd
raw=build/vxd/PALDSRAW.386
out=build/vxd/PALDISP.386
exe=build/dos/PALDISP.EXE
rm -f "$raw" "$out" "$exe"
trap 'rm -f "$out" "$exe"' EXIT
wasm -q -fo=build/vxd/dispent.obj "$src/paldisp.asm"
wasm -q -fo=build/vxd/disptmr.obj "$src/palvtimer.asm"
wasm -q -fo=build/vxd/dispsvc.obj "$src/palvpost.asm"
wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -fo=build/vxd/dispcore.obj "$src/pal_post_probe.c"
wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -fo=build/vxd/disppost.obj "$src/pal_display_post.c"
wlink @"$src/PALDSRAW.LNK"
python3 tools/pack_win31_observe.py --display "$raw" "$out"
wcl -bt=dos -ml -zq -fe="$exe" dos/paldisp.c
test -s "$exe"
trap - EXIT
printf 'Built %s and %s\n' "$out" "$exe"
