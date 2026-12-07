#!/bin/sh
# Run from any directory. Fail immediately on compilation, binding or audit error.
# Does not change the VM, the donor, or SYSTEM.INI.
set -eu
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "Usage: $0 /path/to/vga.drv [ET4K|S3T64]" >&2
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
TARGET=${2:-ET4K}
case "$TARGET" in
    ET4K|S3T64) ;;
    *) echo "Unknown target: $TARGET" >&2; exit 2 ;;
esac
NAME=$(sh tools/driver-name.sh "$TARGET" 31)
OUTPUT="tests/exes/$NAME.DRV"
if [ "$TARGET" = S3T64 ]; then
    PAL_S3_BUILD=1 sh windows/win31/build-palddi.sh
else
    sh windows/win31/build-palwin31.sh
fi
[ -f "$OUTPUT" ]
python3 tools/win31_trial_resources.py "$donor" --extract tests/exes/PALBOOT.res
wrc -q -bt=windows tests/exes/PALBOOT.res "$OUTPUT"
python3 tools/win31_trial_resources.py "$donor" --verify "$OUTPUT"
python3 tools/check_win31_imports.py "$OUTPUT"
python3 tools/check_win31_resident.py "$OUTPUT" --min-code-free 8192
printf '\nReady to copy to VM: %s/%s\n' "$PWD" "$OUTPUT"
