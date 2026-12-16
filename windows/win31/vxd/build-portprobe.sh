#!/bin/sh
set -eu
mkdir -p build/vxd
raw=build/vxd/PALPORAW.386
out=build/vxd/PALPORT.386
rm -f "$raw" "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palpoent.obj windows/win31/vxd/palport.asm
wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -i=include -fo=build/vxd/palpocore.obj windows/win31/vxd/pal_port_probe.c
wlink @windows/win31/vxd/PALPORAW.LNK
python3 tools/pack_win31_observe.py --port "$raw" "$out"
trap - EXIT
