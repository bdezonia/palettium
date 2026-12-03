#!/bin/sh
# Optional Win16 GDI reference EXE; independent of display driver build.
set -eu
cd "$(dirname "$0")/../.."
command -v wcl >/dev/null
mkdir -p tests/exes
rm -f tests/exes/PALVGA.EXE
wcl -bt=windows -ms -zq -l=windows \
    -fe=tests/exes/PALVGA.EXE windows/win31/palvga.c
[ -s tests/exes/PALVGA.EXE ]
printf '%s\n' 'Built tests/exes/PALVGA.EXE (Win16 GDI reference probe).'
