#!/bin/sh
# Separate service qualification. Run from repository root.
set -eu
mkdir -p build/vxd
out=build/vxd/PALSYSVM.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palsent.obj windows/win31/vxd/palsys.asm
wcc386 -3 -mf -ecc -s -zl -zq -fo=build/vxd/palscore.obj windows/win31/vxd/palsys.c
wlink @windows/win31/vxd/PALSYSVM.LNK
python3 tools/check_vxd_probe.py --system-vm --stamp "$out"
trap - EXIT
printf 'Built %s (read-only system VM probe; not a display driver)\n' "$out"
