#!/bin/sh
set -eu
# Native 16-bit DOS diagnostic, separate from all Windows drivers.
mkdir -p build/dos
out=build/dos/PALVCTX.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -i=include -i=hardware/vga_planar \
    -fe="$out" dos/vctx_demo.c hardware/vga_planar/vga_planes.c \
    hardware/vga_planar/vga_state.c
test -s "$out"
trap - EXIT
printf '%s\n' 'Built build/dos/PALVCTX.EXE (16-bit DOS, destructive test on disposable 256KiB VGA VM only).'
