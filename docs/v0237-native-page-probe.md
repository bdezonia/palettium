# v0237 — native private page allocation probe

## Purpose and boundary

v0235 proved native VM lifetime observation. v0236 proved reusable C89
storage leasing and independent planar VGA image backing with host page
services. v0237 connects that same Win386 storage provider to actual
Windows 3.1 VMM services, WITHOUT touching VGA ports, VRAM, traps,
mapping services, the OEM VDD or display drivers.

PALMEM is an independent opt-in diagnostic, not a display driver,
VDD, grabber, provider of actual saved snapshots, or VM lifecycle
replacement. It runs exactly once at Init_Complete, with no hardware
ownership grant. The public DOS query reads only status counters, not
memory, handles, native addresses or commands. No query allocates or
frees memory. PALOBS v0235 remains the proven lifecycle control.

## Native ABI contract

Win3.1-era sources:
- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide, Sections
  "Calling Conventions" and "PageAllocate", "PageFree", "PageGetSizeAddr":
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Norton, Writing Windows Device Drivers (1992), appendix F pp. 338–342:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- RBIL VMM service ordinals:
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html

The C-convention VMM services use DWORD stack arguments right-to-left
and caller stack cleanup. Use local original assembly, no proprietary
DDK source or include dependency. _PageAllocate=00010053h, _PageFree=
00010055h, _PageGetSizeAddr=00010058h. In Win3.x _PageAllocate
returns the memory handle in EAX and separate ring-0 address in EDX.
_PageGetSizeAddr returns page count in EAX and address in EDX.
_PageFree takes the memory HANDLE, not the address, and flags zero.
These are Win3.1-era interfaces, not an assertion of identical Win9x
return semantics.

_PageAllocate(nPages, PG_SYS=1, 0, 0, 0, 0, 0,
PageFixed|PageZeroInit=9). No contiguity or physical alignment
requirements. Private resident blocks, 64 and 256 pages. The wrappers
preserve general registers and flags except return EAX, capture EDX
through a C pointer parameter, and restore ESP by exact argument size.
The packer audits the three complete shim instruction sequences in
both raw and packed LE code and rejects relocation sources inside
them. It uses the existing audited wrapper/LE layout from v0235 with
a separate fixed profile (PALMERAW/PALMEM, 164-byte zero state).

## One-shot test

1. Allocate 256KiB and 1MiB, independently query actual VMM size and
   address of each; reject null, misaligned, overflowed, overlapping
   ranges and duplicate live handles before any memory access.
2. Scan every byte of both blocks for initial zero.
3. Exercise rejected zero-length/out-of-range transfers and explicitly
   cross the 64KiB boundary.
4. Fill both simultaneously live blocks with different offset-dependent
   patterns; verify all 1,310,720 bytes only after both fills.
5. Release both via the v0236 provider. Retain any failed release in
   resident metadata, report failure and retry only during noncritical
   System_Exit. Duplicate live handles violate the provider contract:
   quarantine both, never attempt ambiguous double free.
6. Only report PASS for all four check bits, two actual acquisitions,
   independent VMM page counts 64/256, full verified byte count,
   two frees, zero pending, zero error. A diagnostic failure never
   rejects VM creation or Windows startup through control return codes.

Fixed resident pages are appropriate for this small isolated probe,
not necessarily a final allocation policy for all guests on period
hardware. Peak backing 1.25MiB, released before desktop startup if
successful. Test in disposable VM with sufficient physical RAM;
prefer 16MiB or more to avoid resource pressure. The test does not
depend on installed graphics hardware.

## Build and native test (one Enhanced boot)

From repository root after applying incremental v0237 over v0236:

    sh windows/win31/vxd/build-memprobe.sh
    sh dos/build-vmm-memprobe.sh

The build produces build/vxd/PALMEM.386 and build/dos/PALMEM.EXE.
Preserve PALMERAW.386 if native packer rejects it. No executable
is included in the source patch.

On a disposable working Windows 3.1 VM, shut down Windows first,
make a snapshot and preserve SYSTEM.INI. In [386Enh], remove/comment
the experimental PALOBS.386 device line (and any older PAL*.386 probe
lines); add ONLY this experimental device line:

    device=PALMEM.386

Copy newly built PALMEM.386 to C:\WINDOWS\SYSTEM and PALMEM.EXE to
a location accessible from DOS. Leave all normal display/VDD/grabber
entries and files unchanged. Start Windows Enhanced mode normally.
One ordinary DOS prompt, run:

    PALMEM C:\MEM1.TXT

Send MEM1.TXT regardless of result. No additional Standard-mode,
chipset, fullscreen, repeated lifecycle or UI test required.
Expected report:
- Status=2 checks=000F runs=1
- Acquired=2 freed=2 pending=0
- VMM observed page counts: VGA=64 extended=256
- Error=0 block=0 offset=00000000
- Verified bytes=1310720 expected=1310720
- Result: PASS: NATIVE PRIVATE PAGE BACKING

Error codes: 1 allocate, 2 size/address, 3 alias/duplicate,
4 nonzero fresh page, 5 range, 6 write, 7 read, 8 data mismatch,
9 free. Block 1=256KiB, 2=1MiB, 0=global. Status 0 not run,
1 running, 2 passed, 3 failed. If Windows stalls or fails to boot,
remove PALMEM line offline or restore VM snapshot; do not change
the working display/VDD/grabber pair. If no response, first make
sure the newly built v0237 PALMEM.386 and PALMEM.EXE were copied.

After test remove the PALMEM device line. No production dependency.
Next once native page allocation is confirmed: qualify initial
context construction and per-VM allocation/retirement integration;
keep readiness, physical ownership and mapping fences separate.
Do not capture against active OEM VDD. No VESA or S3 OEM hacks.

## Host validation limitations

Focused C89 full-byte test and injected service failures, DOS mock
reports, LE fixture with all shim bytes independently mutated and
alternate legal immediate encodings, fixed state-size compile check
with freestanding GCC -m32, independent GNU as 32-bit shim encoding
check, and ASan/UBSan (LSan disabled under ptrace).
Actual Open Watcom compiler/linker and native Windows runtime are
not available here. A fixture or alternate assembler check is NOT
evidence of an actual Watcom-built VxD or native service behavior.

Full host regression exit 0, 310 PASS entries. Focused evidence
and suite output: handoff/evidence/v0237-host-focus.log,
handoff/evidence/v0237-host-test-all.log.
