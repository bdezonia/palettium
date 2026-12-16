# v0242 — consolidate the original Win16 PALPROBE DLL build

## Native v0241 follow-up

The user's original log is preserved verbatim in
handoff/evidence/v0241-native-NATIVE.LOG. The v0241 fix removed
all source syntax errors and the flat-model rgfx W124 warning:
again 133/134 native jobs passed, with the sole failure at the
original PALPROBE.DLL link. The unrelated PALPROBE.386 and all
other VxD/Win16/DOS builds and compile-only checks passed. The
remaining warning/error cluster is exclusively from this old DLL:

    Warning! W1027: file clibc.lib(exit.c): redefinition of _exit_ ignored
    Error! E2028: __DLLstart_ is an undefined reference
    Error! E2028: main_ is an undefined reference

The obsolete separate wcc invocation was missing -bd; the WLINK
system selection alone did not establish a matching DLL compiler
and runtime/startup configuration. Rather than patch library
dependencies or explicit entry symbols, use the exact DLL compiler
driver pattern that the user's same run proved for PALCAP, PALDEV,
PALBMP and PALCORE.

## Changes

windows/win31/build-win16.sh now calls:

    wcl -bt=windows -mc -bd -zu -zq -l=windows_dll \
        -i=../../include -fe=PALPROBE.DLL palprobe.c

Declare the existing FAR PASCAL PalettiumAbiProbe function with
the same Watcom source-level __export qualifier as the working
probe DLLs. Preserve the name, bitmask and LibMain logic. Verify
the nonempty DLL and check wdump -x for PALETTIUMABIPROBE, as in
PALDEV/PALBMP. Remove stale output before building; failure cannot
leave a plausible DLL/export report. No fabricated startup routine
or dependency on the display driver's special early-loader flags.

The old subdirectory Makefile delegates to this identical script.
PALPROBE.LNK is retained as historical source/evidence; no current
build invokes it. The actual VxD PALPROBE.LNK is a different file
and is untouched. Native-all still counts exactly 134 jobs.

Host tests use the existing Win16 shims for source logic, plus new
mock-Watcom wrapper tests for exact flags, source export, clean build,
missing export, compilation/link failure, export-dump failure and
both entry points. These cannot prove the actual Watcom link;
the user's earlier sibling-DLL success is the basis for the fix.

## Focused native confirmation

After applying over v0241, only the failing historical native job
needs to be repeated:

    sh windows/win31/build-win16.sh

Expect the nonempty DLL, PALETTIUMABIPROBE in its export list and
PASS: PALPROBE Win16 ABI probe linked/exported. The other 133 jobs
were already demonstrated to pass in the latest native report.
The full native-all remains available but need not be repeated just
for this isolated build recipe. No Win16/DOS/VxD runtime testing,
nor SYSTEM.INI or driver changes. Next: continue independent VDD
system-image bootstrap and new guest initialization policy.

Main host suite: make test exit 0, 95 PASS entries, plus focused
native-plan and strict C89 syntax tests. Full test-all remained
the last v0241 result (326 PASS); not rerun for this isolated
diagnostic-build change. Actual post-fix Watcom link pending.
