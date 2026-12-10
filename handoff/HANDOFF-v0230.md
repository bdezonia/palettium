# v0230 — isolate native startup control dispatch

Increment atop v0229. User's native PALVMM.TXT returned exact
request words; Windows 3.1 Enhanced AX=0A03h. Actual binary supplied,
4627 bytes, statically correct DDB, fixups, cdecl call targets,
client comparisons, and hook target. See docs/v0230-native-startup-marker.md
and handoff/evidence/v0229-native-binary-audit.txt. No actual native
control dispatch proven; do not assume PALLIFE or PALQUERY ran.
No binary changes to previous probes.

New assembly-only PALMARK.386 stops Windows Enhanced startup
intentionally during Device_Init, validates public system VM handle
and calls documented Fatal_Error_Handler with zero hang flags and
a distinct match/mismatch marker. No normal desktop expected.
One disposable snapshot boot only; remove marker line before
resuming Windows. If it produces text, use result to isolate the
next minimal native probe. If not, investigate loader metadata and
control dispatch, do not add more hooks or SHELL paths.

All non-Device_Init notifications return success. No C, guest
pointers, hardware, hooks, allocations, private ID or file IO.
Original display/VDD/grabber unchanged. S3 OEM acceleration deferred.

Host validation: full test-all exit zero, 290 PASS lines. Make emitted
clock-skew warnings on files restored from v0229 archive; tests
completed. Final focused 13 Python LE checks passed, including
all-byte marker mutation and unexpected code-page relocation rejection.
Independent GNU assembly of the marker matched the structural fixture;
native Watcom build and actual VMM execution remain pending.
