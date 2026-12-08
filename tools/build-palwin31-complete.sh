#!/bin/sh
# Run from any directory. Fail immediately on compilation, binding or audit error.
# Does not change the VM, the donor, or SYSTEM.INI.
set -eu
usage()
{
    printf '%s\n' "Usage: $0 [ET4K|S3T64]" \
        "       $0 --donor /path/to/vga.drv [ET4K|S3T64]" \
        "       $0 --original [ET4K|S3T64]  (compatibility alias)" \
        "Default: ET4K, original resources."
}
PAL_RESOURCE_ORIGINAL=1
TARGET=ET4K
case "${1:-}" in
    "")
        [ "$#" -eq 0 ] || { usage >&2; exit 2; }
        ;;
    --help|-h)
        [ "$#" -eq 1 ] || { usage >&2; exit 2; }
        usage
        exit 0
        ;;
    ET4K|S3T64)
        [ "$#" -eq 1 ] || { usage >&2; exit 2; }
        TARGET=$1
        ;;
    --original)
        [ "$#" -le 2 ] || { usage >&2; exit 2; }
        TARGET=${2:-ET4K}
        ;;
    --donor)
        [ "$#" -ge 2 ] && [ "$#" -le 3 ] || { usage >&2; exit 2; }
        PAL_RESOURCE_ORIGINAL=0
        donor=$2
        TARGET=${3:-ET4K}
        ;;
    -*)
        usage >&2
        exit 2
        ;;
    *)
        # Retain old /path/to/vga.drv [target] commands for comparisons.
        [ "$#" -le 2 ] || { usage >&2; exit 2; }
        PAL_RESOURCE_ORIGINAL=0
        donor=$1
        TARGET=${2:-ET4K}
        ;;
esac
export PAL_RESOURCE_ORIGINAL
if [ "$PAL_RESOURCE_ORIGINAL" = 0 ]; then
    case "$donor" in
        /*) ;;
        *) donor=$PWD/$donor ;;
    esac
    if [ ! -f "$donor" ]; then
        echo "Missing donor: $donor" >&2
        exit 2
    fi
fi
cd "$(dirname "$0")/.."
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
# A failed binding/audit must not leave a deployable-looking candidate.
trap 'rm -f "$OUTPUT"' EXIT
trap 'exit 1' HUP INT TERM
if [ "$PAL_RESOURCE_ORIGINAL" = 1 ]; then
    python3 tools/generate-win31-resources.py --name "$NAME" --output tests/exes/PALBOOT.res
else
    python3 tools/win31_trial_resources.py "$donor" --extract tests/exes/PALBOOT.res
fi
wrc -q -bt=windows tests/exes/PALBOOT.res "$OUTPUT"
if [ "$PAL_RESOURCE_ORIGINAL" = 1 ]; then
    python3 tools/generate-win31-resources.py --name "$NAME" --verify "$OUTPUT"
else
    python3 tools/win31_trial_resources.py "$donor" --verify "$OUTPUT"
fi
python3 tools/check_win31_imports.py "$OUTPUT"
python3 tools/check_win31_resident.py "$OUTPUT" --min-code-free 8192
trap - EXIT HUP INT TERM
printf '\nReady to copy to VM: %s/%s\n' "$PWD" "$OUTPUT"
