#!/bin/sh
set -eu
# Native 16-bit DOS diagnostic, separate from all Windows drivers.
mkdir -p build/dos
out=build/dos/PALVCTX.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -i=include -i=hardware/vga_planar -i=hardware/tseng/et4000ax \
    -fe="$out" dos/vctx_demo.c dos/vctx_access.c dos/vctx_qual.c hardware/vga_planar/vga_planes.c \
    hardware/vga_planar/vga_state.c hardware/vga_planar/vga_access.c \
    hardware/tseng/et4000ax/et4k_planes.c hardware/tseng/et4000ax/et4k_state.c \
    hardware/vga_planar/vga_context.c hardware/tseng/et4000ax/et4k_context.c common/rg_video_owner.c \
    hardware/vga_planar/vga_memory.c hardware/tseng/et4000ax/et4k_memory.c
test -s "$out"
trap - EXIT
printf '%s\n' 'Built build/dos/PALVCTX.EXE (16-bit DOS, destructive test on disposable confirmed VGA/ET4000AX VM only).'
