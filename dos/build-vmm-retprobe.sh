#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALRET.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wasm -q -fo=build/dos/palretasm.obj dos/palretasm.asm
wcl -bt=dos -ml -ecc -zq -fe="$out" dos/palret.c build/dos/palretasm.obj
test -s "$out"
trap - EXIT
printf 'Built %s (isolated V86 retirement diagnostic)\n' "$out"
