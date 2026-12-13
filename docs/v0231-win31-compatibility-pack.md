# v0231 — controlled Win3.1 LE compatibility packaging

## Evidence and strategy

v0230 PALMARK did not stop Windows startup or produce its marker.
The exact guest SYSTEM.INI and installed PALMARK were supplied:
the correct device line is under [386Enh], the binary passes
the prior audit. The maintainer supplied three reference files:
the active ET4000AX VDDTLI4.386, configured VTDAPI.386, and
previously used S3 VDDS3764.386. They are used exclusively for
format inspection; none is a build input. See the metadata
comparison in handoff/evidence/v0231-reference-metadata.txt.

All four files use the Win3.x LE module flags 8020h. The three
reference images share the zero-based first object, 2045h
permanent code/data object, sector-aligned disk pages, nonzero
preload count, DDB export entry flags 03h and DDB in object one.
The Watcom PALMARK instead has a separate writable DDB object,
base 10000h, two pages, first page at offset 1A8h (unaligned),
preload count zero and entry flags 01h. Its MZ length covers the
128-byte stub rather than the file. VTDAPI has no real-mode
entry, as does PALMARK. The reference SDK/DDB versions vary;
there is no evidence that its 030Ah version is wrong.

These are observations, not a determination of individual
static loader requirements. In particular we do not assume
that all section layouts supported by later Windows loaders
work in Windows 3.1. Change the format as a group to establish
a positive control, then narrow individual compatibility
requirements if positive. Do not change protected-mode logic
at the same time.

## New experimental packer

tools/pack_win31_marker.py consumes only our existing audited
assembly-only PALMARK.386 in its observed Watcom layout. It
extracts the exact code bytes and constructs an original LE
wrapper with one permanent object, the DDB at the aligned end,
one 32-bit internal relocation to its control entry, base 0,
one preload page at a 512-byte boundary, ordinal-one entry
flags 03h, full MZ file length, and a fresh resident module name
PALCOMP. Use the observed undefined-style order 80000000h
(VTDAPI), still no device ID. No imported modules, API, service
table, real-mode entry, hardware code or extra hooks. No OEM
bytes are read by the tool. The Watcom-generated DOS stub is
retained with its length fields updated. The LE metadata and
DDB are written from independent field definitions.

The existing PALMARK code and message text are byte-identical,
so PALCOMP displays the old v0230 marker on purpose. The strict
input audit rejects arbitrary files, other probes, unexpected
relocations, and extra code bytes. Output is parsed and audited
again; layout, exact code, DDB, internal fixup, MZ size and
table extents are checked. The entire object fits in one page.
This is a tiny diagnostic packer, not a general C/LE linker.
Only if the new format is native-qualified should we generalize
a packaging adapter for the production reusable C89 VMM layer.

Original source was assembled and linked by the user for
PALMARK. The new packer ran against that actual 4587-byte
binary without Watcom on this host. It emitted a standalone
PALCOMP recognized by file(1) as a Windows 3.10 LE VxD.
The reference files are not needed by any script or test.

## Native test (intentional startup stop, one boot)

Apply the v0231 incremental patch atop v0230. From repo root
either use the already existing native PALMARK build:

    python3 tools/pack_win31_marker.py build/vxd/PALMARK.386 build/vxd/PALCOMP.386

or rebuild both from original sources:

    sh windows/win31/vxd/build-compatprobe.sh

Copy build/vxd/PALCOMP.386 to C:\WINDOWS\SYSTEM, back up
SYSTEM.INI on disposable VM snapshot, and replace the PALMARK
line with:

    device=C:\WINDOWS\SYSTEM\PALCOMP.386

Do not change the display/VDD/grabber or install other probes.
From real DOS run WIN /3. The test intentionally returns to DOS
with one of the same messages if Device_Init reaches the code:

    PALMARK v0230: system VM match
    PALMARK v0230: system VM mismatch

Report exactly whether Windows stops, which message appears,
or whether it opens normally. Do not expect a DOS-window
report. Remove PALCOMP from SYSTEM.INI before normal use.
If native success, isolate metadata changes on host and one
or two controlled probes; if silent, inspect loader and real
mode init separately. S3 OEM acceleration remains deferred.

Public format references:
- https://open-watcom.github.io/open-watcom-v2-wikidocs/lguide.html
  (static Windows VxD link mode)
- https://geoffchappell.com/notes/windows/archive/vxdldr.htm
  (WfW3.11 dynamic-loader LE field descriptions, not evidence of
   static Windows 3.1 requirements)
