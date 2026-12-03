#!/bin/sh
set -eu
# From repo root, with Open Watcom v2 configured.
mkdir -p build/dos
wcl -bt=dos -ml -zq -i=include -i=hardware/vga_planar \
    -fe=build/dos/PALPLAN.EXE \
    dos/planar_demo.c common/rgfx.c common/rg_fixed16.c \
    hardware/vga_planar/planar4.c hardware/vga_planar/vga_palette.c
printf '%s\n' 'Built build/dos/PALPLAN.EXE (16-bit DOS).'
