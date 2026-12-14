# v0233 — native PALQ32 PASS and shared registry observation

Corrected user report PALVMM(2).TXT is preserved as
handoff/evidence/v0232-native-PALVMM.TXT. AX=504C BX=0229
CX=C38F DX=0007 SI=0004 DI=0002, qualified native lifecycle PASS.
Earlier NO RESPONSE attachment was the wrong report. Native C89,
LE relocation, VMM services, V86 hook and DOS client frame now
demonstrated. Don't revisit the successful loader or repeat the test.

Read docs/v0233-native-lifecycle-registry.md. New host-only C89
pal_vm_observe connects verified VMM control inputs to the actual
shared registry, separates native initialization from video readiness,
observes multi-guest teardown/reuse, keeps all video grants denied.
Diagnostic capacity five; no common registry limit, no hardware,
no snapshot publication, no existing VxD or DOS helper changes.
Focused strict C89 and ASan/UBSan tests pass. 32-bit GCC size estimate
3,573 code bytes and 340 observer state; no undefined symbols.
This is not a native build. No new native testing required.

Next: new resident observer VxD and DOS query protocol, actual
Watcom object/fixup assessment and validated multi-page LE packaging
as needed. Maintain PALQ32 as known-good control. Native testing of
multiple VM lifetimes (create, stop, destroy, handle reuse) before
real VDD video grants. Real capture/map needs separately qualified
fences and backing. No VESA or S3 OEM acceleration debugging.

Full main + all standalone host regression suite exit zero, 294 PASS
lines. Evidence includes native report, focused sanitizer log, full host
log and compiler-only 32-bit footprint measurement.
