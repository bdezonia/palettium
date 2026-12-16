#!/bin/sh
# Original Win16 toolchain probe DLL; NOT a display driver.
set -eu
cd "$(dirname "$0")"
: "${WATCOM:?Set WATCOM and Open Watcom PATH first}"
command -v wcl >/dev/null
command -v wdump >/dev/null
out=PALPROBE.DLL
exports=PALPROBE.EXPORTS.txt
rm -f "$out" "$exports"
trap 'rm -f "$out" "$exports"' EXIT
# Same native DLL compiler/linker path as PALCAP, PALDEV and PALBMP.
# -bd is needed at compilation too; selecting a DLL only in WLINK
# is not sufficient. WCL supplies the matching DLL startup/runtime.
wcl -bt=windows -mc -bd -zu -zq -l=windows_dll \
    -i=../../include -fe="$out" palprobe.c
test -s "$out"
wdump -x "$out" > "$exports"
grep -iq 'PALETTIUMABIPROBE' "$exports"
cat "$exports"
trap - EXIT
printf '%s\n' 'PASS: PALPROBE Win16 ABI probe linked/exported (NOT a display driver).'
