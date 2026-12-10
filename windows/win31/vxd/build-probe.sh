#!/bin/sh
# Run from repository root with Open Watcom v2 on PATH.
set -eu
mkdir -p build/vxd
out=build/vxd/PALPROBE.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palentry.obj windows/win31/vxd/palprobe.asm
wcc386 -3 -mf -ecc -s -zl -zq -fo=build/vxd/palcore.obj windows/win31/vxd/palprobe.c
wlink @windows/win31/vxd/PALPROBE.LNK
python3 tools/check_vxd_probe.py --stamp "$out"
trap - EXIT
printf 'Built %s (experimental; not a display driver)\n' "$out"
