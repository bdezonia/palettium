#!/bin/sh
# Run from any directory. Fail immediately on compilation, binding or audit error.
# Does not change the VM, the donor, or SYSTEM.INI.
set -eu
if [ "$#" -ne 1 ]; then
    echo "Usage: $0 /path/to/vga.drv" >&2
    exit 2
fi
case "$1" in
    /*) donor=$1 ;;
    *) donor=$PWD/$1 ;;
esac
if [ ! -f "$donor" ]; then
    echo "Missing donor: $donor" >&2
    exit 2
fi
cd "$(dirname "$0")/.."
sh windows/win31/build-palwin31.sh
[ -f tests/exes/PALWIN31.DRV ]
python3 tools/win31_trial_resources.py "$donor" --extract tests/exes/PALBOOT.res
wrc -q -bt=windows tests/exes/PALBOOT.res tests/exes/PALWIN31.DRV
python3 tools/win31_trial_resources.py "$donor" --verify tests/exes/PALWIN31.DRV
python3 tools/check_win31_imports.py tests/exes/PALWIN31.DRV
python3 tools/check_win31_resident.py tests/exes/PALWIN31.DRV --min-code-free 8192
printf '\nReady to copy to VM: %s/tests/exes/PALWIN31.DRV\n' "$PWD"
