#!/bin/sh
set -eu
mkdir -p build/vxd
raw=build/vxd/PALOBRAW.386
out=build/vxd/PALOBS.386
rm -f "$raw" "$out"
trap 'rm -f "$out"' EXIT
for tool in wasm wcc386 wlink python3; do
    command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
wasm -q -fo=build/vxd/palobent.obj windows/win31/vxd/palobserve.asm
compile() {
    wcc386 -3 -mf -ecc -ei -zp4 -zc -s -zl -zq -os -i=include -fo="$1" "$2"
}
compile build/vxd/palobcore.obj windows/win31/vxd/pal_vm_observe.c
compile build/vxd/palobquery.obj windows/win31/vxd/pal_observe_query.c
compile build/vxd/palobvm.obj common/rg_video_vm.c
compile build/vxd/palobowner.obj common/rg_video_owner.c
wlink @windows/win31/vxd/PALOBRAW.LNK
# Preserve raw WLINK output if the narrow packer rejects it, for audit.
python3 tools/pack_win31_observe.py "$raw" "$out"
trap - EXIT
