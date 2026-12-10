#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALVMM.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -fe="$out" dos/palvmm.c
test -s "$out"
trap - EXIT
printf 'Built %s (DOS-side lifecycle report reader)\n' "$out"
