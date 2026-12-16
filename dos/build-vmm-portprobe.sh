#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALPORT.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -fe="$out" dos/palport.c
test -s "$out"
trap - EXIT
printf 'Built %s (fixed non-video port IN-only diagnostic)\n' "$out"
