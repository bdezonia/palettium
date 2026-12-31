#!/bin/sh
set -eu
mkdir -p build/vxd
raw=build/vxd/PALRTRAW.386
out=build/vxd/PALRET.386
rm -f "$raw" "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palrtent.obj windows/win31/vxd/palret.asm
wasm -q -fo=build/vxd/palrtsvc.obj windows/win31/vxd/palretsvc.asm
wasm -q -fo=build/vxd/palrtmem.obj windows/win31/vxd/palmemsvc.asm
wasm -q -fo=build/vxd/palrtclk.obj windows/win31/vxd/palclock.asm
flags='-3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -i=include -i=windows/win31/vxd'
wcc386 $flags -fo=build/vxd/palrtcore.obj windows/win31/vxd/pal_ret_probe.c
wcc386 $flags -fo=build/vxd/palrtclt.obj windows/win31/vxd/pal_v86_client.c
wcc386 $flags -fo=build/vxd/palrtnat.obj windows/win31/vxd/pal_ret_native.c
wcc386 $flags -fo=build/vxd/palrtcpu.obj common/rg_v86_byte.c
wlink @windows/win31/vxd/PALRTRAW.LNK
python3 tools/pack_win31_observe.py --retirement "$raw" "$out"
trap - EXIT
