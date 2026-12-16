#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALBACK.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -fe="$out" dos/palback.c
test -s "$out"
trap - EXIT
printf 'Built %s (DOS-side VM backing report reader)\n' "$out"
