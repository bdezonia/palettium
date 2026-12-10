#!/bin/sh
set -eu
mkdir -p build/vxd
out=build/vxd/PALMARK.386
rm -f "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palment.obj windows/win31/vxd/palmark.asm
wlink @windows/win31/vxd/PALMARK.LNK
python3 tools/check_vxd_probe.py --marker --stamp "$out"
trap - EXIT
printf 'Built %s (intentional startup-stop diagnostic; never a normal driver)\n' "$out"
