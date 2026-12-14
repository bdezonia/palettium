#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALOBS.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -fe="$out" dos/palobs.c
test -s "$out"
trap - EXIT
printf 'Built %s (DOS-side VM registry report reader)\n' "$out"
