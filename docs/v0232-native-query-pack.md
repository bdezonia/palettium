# v0232 — native-proven LE layout for C89 lifecycle probe

## What v0231 established

The maintainer observed splash screen, the exact PALMARK v0230
system VM match text on the real DOS console, and termination
of Windows as designed. This establishes a working protected-mode
control entry and native Get_Sys_VM_Handle / Fatal_Error_Handler
service bridge, not merely acceptance of the filename or a
self-consistent host audit. See handoff/evidence/v0231-native-marker.txt.

The group of LE format changes from v0231 is sufficient for that
probe. Which individual differences are necessary remains unknown.
Do not use up multiple native boots isolating each field before
trying the intended C89 boundary. Keep the proven packaging together
for now, and only simplify it when evidence supports that decision.

## Extend the compatibility packer

tools/pack_win31_marker.py now also accepts --query for the previously
audited PALQUERY.386 Watcom output. This is a narrow, deliberately
fail-closed packaging step for our two small test devices, not a
general-purpose LE linker. No OEM files or proprietary DDK binary
is an input. The existing marker mode remains byte-identical.

The query input must have exactly two single-page objects (code,
DDB/state), an ordinal-one DDB at DATA+0, 28 zero state bytes
at DATA+56, and three simple internal 32-bit offset fixups:
two exact state-pointer operands in the audited wrappers and one
DDB control pointer. The wrapper's two compiler calls must target
distinct addresses in the preceding same-object code, so no
relative code relocations are needed. Unknown fixups, layout,
extra wrapper code or initialized state are rejected. The compiled
C code is preserved rather than rewritten.

The output PALQ32.386 has the same canonical one-object 2045h
layout as successful PALCOMP (zero-based image, preload count one,
512-byte physical file-page offset, entry flags 03h, full MZ length,
DDB ordinal one in permanent object), with its own name. It moves
DDB/state just after the aligned code extent, rebases the two
absolute state pointer operands to the new offset and emits the
three matching loader fixups. All near call displacements and
other code bytes are unchanged. The new DDB keeps the original
control offset and no exported V86/PM API or service table.
Output is independently parsed and checked against the original
code with exactly those two operand patches, expected control,
zero state, and exact LE table/relocation shape.

Actual supplied v0229 PALQUERY.386 (4627 bytes) was packed on
host into 1615-byte PALQ32.386. The earlier actual PALMARK was
also repacked and SHA256 is identical to v0231 PALCOMP.
Host fixture validates the relocation model at two nonzero runtime
bases and rejects malformed records, incorrect pointer operands,
unrecognized wrapper and stale output. Neither native Watcom
execution nor Windows execution occurs on the host.

No C89 lifecycle logic is changed. PALQ32 uses exactly the same
v0229 six-register query protocol and existing PALVMM.EXE. The
DOS report will still say v0229 (protocol and helper unchanged).
This probe does not deliberately stop startup, in contrast to
PALCOMP. It is not a video device, VDD, or normal production driver.

## One native query test

Apply v0232 over v0231. If the previously built source
build/vxd/PALQUERY.386 is present, one command suffices:

    python3 tools/pack_win31_marker.py --query build/vxd/PALQUERY.386 build/vxd/PALQ32.386

Otherwise rebuild from original sources:

    sh windows/win31/vxd/build-query32.sh

If the previous PALVMM.EXE is missing from the VM or build, build
it using the original command:

    sh dos/build-vmm-query.sh

Exit Windows and snapshot/back up the working ET4000AX VM.
Remove PALCOMP/PALMARK line (important: intentionally stops startup)
and any previous Palettium experimental VxD line. Copy PALQ32.386
into C:\WINDOWS\SYSTEM, and set the single experimental line
under [386Enh]:

    device=C:\WINDOWS\SYSTEM\PALQ32.386

Boot Enhanced normally; no expected popup or startup stop.
Open a DOS prompt and use the existing C:\PALVMM.EXE:

    C:
    CD \
    PALVMM.EXE

Send C:\PALVMM.TXT regardless of returned result, note normal
startup/exit. Remove the probe entry afterward. No display/VDD/
grabber or chipset change; no Standard-mode test and no S3 OEM
acceleration work. If there is a reply, inspect flags and raw VM
lifecycle bits; if absent, isolate native state and hook dispatch
without revisiting the already-proven code packaging.
