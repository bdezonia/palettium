#!/bin/sh
set -eu
mkdir -p build/dos
out=build/dos/PALMEM.EXE
rm -f "$out"
trap 'rm -f "$out"' EXIT
wcl -bt=dos -ml -zq -fe="$out" dos/palmem.c
test -s "$out"
trap - EXIT
printf 'Built %s (DOS-side private page allocation report reader)\n' "$out"
