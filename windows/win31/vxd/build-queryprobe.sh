#!/bin/sh
set -eu
mkdir -p build/vxd
out=build/vxd/PALQUERY.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palqent.obj windows/win31/vxd/palquery.asm
wcc386 -3 -mf -ecc -s -zl -zq -fo=build/vxd/pallcore.obj windows/win31/vxd/pallife.c
wcc386 -3 -mf -ecc -s -zl -zq -fo=build/vxd/palqcore.obj windows/win31/vxd/palquery.c
wlink @windows/win31/vxd/PALQUERY.LNK
python3 tools/check_vxd_probe.py --query --stamp "$out"
trap - EXIT
printf 'Built %s (opt-in V86 lifecycle query; not a display driver)\n' "$out"
