#!/bin/sh
set -eu
# From repository root, with Open Watcom v2 configured.
mkdir -p build/dos
wcl -bt=dos -ml -zq -i=include -i=hardware/s3/trio64 \
    -fe=build/dos/S3TEST.EXE \
    dos/s3trio_demo.c common/rgfx.c common/rg_hardware.c \
    hardware/s3/trio64/s3trio.c hardware/s3/trio64/s3engine.c
printf '%s\n' 'Built build/dos/S3TEST.EXE (16-bit DOS).'
