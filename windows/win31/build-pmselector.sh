#!/bin/sh
# Optional owned-RAM diagnostic only; no video hardware or VxD.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p tests/exes
rm -f tests/exes/PALPSEL.EXE
wasm -q -fo=tests/exes/palps16.obj windows/win31/palps16.asm
wcl -bt=windows -ml -zq -l=windows -fe=tests/exes/PALPSEL.EXE \
    windows/win31/palpsel.c windows/win31/pal_pm_selector.c tests/exes/palps16.obj
test -s tests/exes/PALPSEL.EXE
