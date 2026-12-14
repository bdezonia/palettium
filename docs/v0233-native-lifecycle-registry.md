# v0233 — native lifecycle qualified; shared registry observation

## Native milestone

The corrected v0232 PALQ32 report, preserved verbatim in
handoff/evidence/v0232-native-PALVMM.TXT, says:

    Windows enhanced-mode detection AX=0A03
    Reply AX=504C BX=0229 CX=C38F DX=0007 SI=0004 DI=0002
    Result: PASS: QUALIFIED NATIVE LIFECYCLE

All required flags are set: system VM validated, first guest reached
the qualified creation/critical-init/init sequence, and the querying
VM is the recorded guest. 00h, 01h, 02h, 03h, 07h, 08h, 09h, 0Eh and
0Fh were observed. The last two are VM_Resume and Set_Device_Focus;
the old helper intentionally printed their numeric values only.
They are a **bitmap**, not a sequence trace or per-VM event record.
In particular the report saw Resume but not Suspend; do not assume
every Resume must follow a Suspend observed by our device.

The prior attachment PALVMM(1).TXT was an old negative report;
the maintainer corrected it with PALVMM(2).TXT. Use the latter.
This establishes the native-proven LE layout, real VMM control
dispatch, Get_Sys_VM_Handle, resident state relocations, Watcom
C calling convention, client frame and interrupt-chain call/reply.
The negative early experiments are not grounds to change any
of those now-working interfaces. No actual physical ownership,
video port/page virtualization, capture/restore, VDD or grabber
behavior has been demonstrated by PALQ32.

## Host-side shared registry integration

New pal_vm_observe.[ch] is a C89 diagnostic adapter for the next
native lifecycle qualification. It calls the actual common
RG_VideoVmRegistry and RG_VideoOwner implementation; it does not
introduce a parallel registry implementation or reimplement
generation semantics. System VM attached first after validated
Device_Init, then guest entries with independent identity tokens.
The fixed five entries (one system + up to four guests) are a
diagnostic capacity, not a limit in the production common registry.

An identity token is NOT a saved image. The adapter never calls
publish, ready, resume or select on the common registry. Its owner
callbacks reject all hardware operations and count unexpected calls.
All attached entries stay RG_VM_CREATING until stopped. Neither
native VM_Init nor a focus/resume notification can confer virtual
or physical video access. Native init/termination evidence is
separate from the registry's video readiness.

| VMM event | Diagnostic action |
| --- | --- |
| Device_Init | Compare system handles, initialize idle registry, attach system token |
| Init_Complete / Sys_VM_Init | Record native system lifecycle, no image publication |
| Create_VM | Attach guest with a fresh nonzero generation |
| VM_Critical_Init / VM_Init | Check per-guest sequence; count successful initialization |
| VM_Suspend / VM_Resume | Record native scheduling status only, not registry video state |
| Set_Device_Focus | Record notification only, no selection |
| VM_Terminate | Record normal termination intent; guest may still execute real-mode code |
| VM_Not_Executeable | Stop guest registry entry; retain its token until destruction |
| Destroy_VM | Stop if necessary, detach exact current generation |
| Sys_VM_Terminate | Block new guests; defer observer teardown |
| System_Exit / Sys_Critical_Exit | Retire remaining entries, guests first; do not invent individual Destroy_VM evidence |

The observer counts misses (unknown/lost handle, capacity) and refusals
(invalid control sequencing or registry operation). Return values are
diagnostic outcomes, NOT native CF results: no diagnostic capacity loss
can veto a VMM control call. A missing entry is never manufactured from
a late notification and no other entry is evicted on capacity pressure.
Generation references are valid only for this registry lifetime. The
observer can be torn down even after partial boot. System teardown does
not increment guest stop/destroy counts; normal destroy fallback does
count the logical stop if an entry was still attached. Counters are
diagnostic unsigned longs, not lifetime security tokens.

No new native binary in this patch. The adapter is a stepping stone,
not a new display-driver architecture. The real VDD must separately
allocate actual complete per-VM video images, prepare and publish those
images, fence routes, and use the shared mapping coordinator to revoke
physical grants and resolve capture/restore faults. Do not reuse this
observer's dummy identities or rejecting hardware backend in that path.

Public interface references (no implementation code reused):
- MS Win3.0 DDK Virtual Device Adaptation Guide §§17.4.2–17.5,
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Norton, Writing Windows Device Drivers (1992), p. 120,
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Win3.1 control message values from DDK VMM.INC summarized at
  https://fileformats.org/code/program/386/

## Validation

Strict C89 tests replay the v0232 native bitmap (a possible ordering,
not an observed trace), prove no grants after every notification,
exercise concurrent guests, normal termination/stop/late destroy,
abnormal termination and missing prior stop, reusing an identical
handle with new generation, partial init, unknown handles, capacity
pressure, invalid handle and sequencing, shutdown order and teardown
before Device_Init. Sanitized host run also passes.

A freestanding 32-bit GCC compile and relocatable link of the actual
observer+registry+owner sources yielded 3,573 bytes of text, no unresolved
symbols and 340 bytes of observer state. This is a size estimate only:
not Watcom output, not native execution. With the control wrapper,
DDB, interrupt query reply and LE padding the next diagnostic is
likely to exceed the single-page invariant of the v0232 packer. The
next packaging step should support validated multi-page code and data
relocations while preserving the successful v0231/v0232 header/layout
properties. Do not relax static audits or assume all relocations are
the three known PALQ32 fixups.

## Next milestone

Keep PALQ32 and PALVMM as the untouched, native-proven control.
No additional native test is needed for v0233. Next build the new
observer as a separate resident C89 probe exposing explicit create/
initialized/stopped/destroyed counts and generation information to
a versioned DOS helper, using the proven V86 interrupt hook. Qualify
real multi-guest creation and cleanup, possibly closing the original
guest and querying from a second. Inspect actual Watcom object/fixup
shape before packing it; validate multi-page output independently.
Continue to defer S3 OEM acceleration, physical VDD takeover and VESA.

Full host test-all exited zero (294 PASS lines); focused sanitizer
log and full regression output are included in handoff/evidence.
