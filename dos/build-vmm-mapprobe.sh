#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALMAP.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -fe="$out" dos/palmap.c
test -s "$out"
trap - EXIT
printf 'Built %s (isolated V86 page read-only diagnostic)\n' "$out"
