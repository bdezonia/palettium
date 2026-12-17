#!/bin/sh
set -eu
mkdir -p build/vxd
raw=build/vxd/PALMPRAW.386
out=build/vxd/PALMAP.386
rm -f "$raw" "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palmpent.obj windows/win31/vxd/palmap.asm
wasm -q -fo=build/vxd/palmpsvc.obj windows/win31/vxd/palmapsvc.asm
wasm -q -fo=build/vxd/palmpmem.obj windows/win31/vxd/palmemsvc.asm
wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -i=include -fo=build/vxd/palmpcore.obj windows/win31/vxd/pal_map_probe.c
wlink @windows/win31/vxd/PALMPRAW.LNK
python3 tools/pack_win31_observe.py --mapping "$raw" "$out"
trap - EXIT
