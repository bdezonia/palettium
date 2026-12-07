# v0177–v0179: original Trio64 2D engine

## Native baseline

The v0176 DOS test passed on original S3 Trio64 ID 8811h, revision
00h, reported 4096 KiB. Native BIOS mode 69h, 640x480x256, pitch
640 bytes, all visible banks isolated, normal swatches and white
diagonals, mode 03h restored. The earlier Trio32 ID 8810h refusal is
also recorded. See handoff/evidence/v0176-PALS3.TXT and
v0176-s3-screen.png. No changes to ET4000AX or Windows in this batch.

## Implementation

- v0177: opt-in engine initialization and solid rectangle fill via
  original S3 8514-style 16-bit port I/O. The mode backend owns
  CRTC gate/pitch changes. The engine sets visible scissor, pixel
  control and masks; bounded idle/FIFO waits before setup and after
  submission maintain coherence with the banked aperture.
- v0178: same-screen visible INDEX8 BitBlt, with all sixteen binary
  source/destination ROPs mapped to the S3 mix register. Destination
  identity is a no-op; overlap traversal uses appropriate X/Y direction.
- v0179: DOS ACCEL diagnostic with RAM software-rendered reference
  and native engine counters. INFO and DRAW retain the software path.

The backend overrides only RG_Ops.fill and RG_Ops.blit. Shared
software handles clipped transfers and other surfaces; line, cursor,
text and other operations are not newly accelerated. No second
renderer, no VESA, no MMIO, no Windows activation. If an engine
wait times out, latch a fault, guard aperture access and never
blindly replay a potentially partially executed ROP in software.
A faulted engine is reset on close before BIOS restore. This is
a synchronous functional milestone, not a performance benchmark.

## Host evidence

Full test-all passed, 224 PASS reports. Independent host engine model
tests every binary ROP in six overlapping directions (96 cases),
solid fill, complete framebuffer equality, clipped fallback, FIFO
batch size, no CPU aperture traffic on accelerated operations, and
fault behavior before/after command submission. S3 ASan/UBSan passed
(LSan disabled). DOS source compiles against host stubs; actual
Watcom compilation and emulator engine validation still required.

## Native test

Use the same separate original Trio64 DOS VM as the successful v0176 test.
Build from repository root:

    sh dos/build-s3trio.sh

Replace build/dos/S3TEST.EXE in DOS with the newly built executable.
Run from DOS mode 03h:

    S3TEST ACCEL

The test first verifies identity, mode and bank isolation, then
compares the engine with the software renderer: two fills, 96 ROP/
overlap cases, clipped fill and cross-device fallback. The reference
rectangle crosses a 64 KiB aperture boundary. On success the familiar
swatch/diagonal picture appears. Press Q to restore text mode and
send PALS3.TXT. Expected final log:
- v0179, bank isolation PASS, ENGINE stage=4 fault=0 submitted=0
- Fills=258 Blits=91 Fallbacks=2 comparisons=99
- Engine validation PASS, restored BIOS mode=03

A refusal/failure should return to DOS without waiting for Q; send
the log even if the picture never appears. INFO/DRAW are unchanged
and not required again unless diagnosing failure. Do not install
anything into Windows yet, and no map is required.

## Next

After native engine correctness pass, introduce the first S3 Windows
3.1 driver through a shared OS adapter, explicit chipset session
and VDD policy. Keep the established ET4000AX driver stable and
do not advertise unsupported modes or capabilities. Measure actual
speed separately; VM behavior is not physical performance proof.

Reference: S3 Incorporated, *Trio32/Trio64 Integrated Graphics
Accelerators*, DB014-B, March 1995, engine commands and register
descriptions: https://www.bitsavers.org/components/s3/DB014-B_Trio32_Trio64_Graphics_Accelerators_Mar1995.pdf
