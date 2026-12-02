#!/bin/sh
# Optional GDI API probe; not a driver.
set -eu
cd "$(dirname "$0")/../.."
command -v wcl >/dev/null
mkdir -p tests/exes
wcl -bt=windows -ms -zq -l=windows -fe=tests/exes/PALPIX.EXE windows/win31/palpix.c
[ -s tests/exes/PALPIX.EXE ]
printf '%s\n' 'Built tests/exes/PALPIX.EXE (Win16 public GDI probe).'
