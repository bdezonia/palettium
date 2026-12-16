#!/bin/sh
set -eu
mkdir -p build/vxd
raw=build/vxd/PALMERAW.386
out=build/vxd/PALMEM.386
rm -f "$raw" "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palmeent.obj windows/win31/vxd/palmem.asm
wasm -q -fo=build/vxd/palmesvc.obj windows/win31/vxd/palmemsvc.asm
compile() {
    wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -i=include -fo="$1" "$2"
}
compile build/vxd/palmecore.obj windows/win31/vxd/pal_mem_probe.c
compile build/vxd/palmealloc.obj windows/win31/vxd/pal_vmm_alloc.c
wlink @windows/win31/vxd/PALMERAW.LNK
python3 tools/pack_win31_observe.py --memory "$raw" "$out"
trap - EXIT
