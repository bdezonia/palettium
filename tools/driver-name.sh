#!/bin/sh
# Canonical DOS 8.3 driver basename. The build selects the real backend
# and OS; this helper does not imply any particular target is supported.
set -eu
LC_ALL=C
export LC_ALL
if [ "$#" -ne 2 ]; then
    echo "Usage: $0 HARDWARE_ID OS_ID" >&2
    exit 2
fi
case "$1" in
    ''|*[!A-Z0-9]*) echo 'Invalid hardware ID' >&2; exit 2 ;;
esac
if [ "${#1}" -gt 5 ]; then
    echo 'Hardware ID must contain at most five characters' >&2
    exit 2
fi
case "$2" in
    31|3W|95|98) ;;
    *) echo 'Invalid OS ID' >&2; exit 2 ;;
esac
printf 'P%s%s\n' "$1" "$2"
