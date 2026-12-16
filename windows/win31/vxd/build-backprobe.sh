#!/bin/sh
set -eu
mkdir -p build/vxd
raw=build/vxd/PALBKRAW.386
out=build/vxd/PALBACK.386
rm -f "$raw" "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palbkent.obj windows/win31/vxd/palback.asm
wasm -q -fo=build/vxd/palbksvc.obj windows/win31/vxd/palmemsvc.asm
compile() {
    wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -i=include -i=hardware/vga_planar -fo="$1" "$2"
}
compile build/vxd/palbkcore.obj windows/win31/vxd/pal_back_probe.c
compile build/vxd/palbklife.obj windows/win31/vxd/pal_vm_backing.c
compile build/vxd/palbkalloc.obj windows/win31/vxd/pal_vmm_alloc.c
compile build/vxd/palbkstore.obj hardware/vga_planar/vga_vm_storage.c
compile build/vxd/palbkvm.obj common/rg_video_vm.c
compile build/vxd/palbkowner.obj common/rg_video_owner.c
wlink @windows/win31/vxd/PALBKRAW.LNK
python3 tools/pack_win31_observe.py --backing "$raw" "$out"
trap - EXIT
