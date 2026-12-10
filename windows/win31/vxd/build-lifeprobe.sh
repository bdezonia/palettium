#!/bin/sh
# Opt-in diagnostic; run from repository root.
set -eu
mkdir -p build/vxd
out=build/vxd/PALLIFE.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/pallent.obj windows/win31/vxd/pallife.asm
wcc386 -3 -mf -ecc -s -zl -zq -fo=build/vxd/pallcore.obj windows/win31/vxd/pallife.c
wlink @windows/win31/vxd/PALLIFE.LNK
python3 tools/check_vxd_probe.py --lifecycle --stamp "$out"
trap - EXIT
printf 'Built %s (experimental one-shot lifecycle message; not a display driver)\n' "$out"
