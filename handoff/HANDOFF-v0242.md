# v0242 — original PALPROBE.DLL startup/link repair

Actual v0241 native master 133/134, archived verbatim as
evidence/v0241-native-NATIVE.LOG. Previous stray C token fixed,
rgfx W124 gone. Only old Win16 PALPROBE.DLL link fails: missing
__DLLstart_ and main_, duplicate exit runtime warning. All other
native recipes and 99 compile-only checks passed.

Use the same WCL -bd -l=windows_dll recipe as the native-passing
PALCAP/PALDEV/PALBMP/PALCORE. Existing PalettiumAbiProbe now has
source-level __export; wdump verifies export. Fresh artifact
and failure cleanup guards. Old subdirectory Makefile delegates
to canonical script; retain old PALPROBE.LNK as historical,
do not invoke. VxD PALPROBE.386 completely unchanged.
Host syntax and mocked DLL build/failed output/export checks
passed. Actual Watcom link pending.

Only ask for:
    sh windows/win31/build-win16.sh
No reason to repeat all 134 native jobs or Windows tests to
confirm this isolated historical DLL. Next architectural step
is still first system seed and guest initialization authority.
See docs/v0242-probe-dll-build.md.

Main host make test exit 0, 95 PASS entries including new wrapper
test and source/logic probe. Strict C89 syntax check passed.
Full test-all was already green in v0241 (326); not repeated
for isolated diagnostic-build/shim change. Evidence/v0242-host-test.log.
