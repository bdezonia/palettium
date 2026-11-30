# v0099 — Win16 huge memory DDB support (native validation pending)

## Evidence and scope

v0098 Standard and Enhanced Calculator/Clock controls and Paint launch
retested; normal shutdown. PALBOOTA.TXT and PALBOOTB(1).TXT contain no
BITMAP REJECT, but both report GDIINFO RASTER=0191 and TEXT FAIL REASON=0004.
Paint reports memory shortage and draws a black canvas at 320x240; 128x128
works. Follow-up Standard tests at 256x128, 256x254, 256x255, 256x256,
512x128 and 128x512 succeed; 256x257 fails. At 8bpp, failure starts above
64 KiB, consistent with the missing RC_BITMAP64 (0008h) capability.
GDI may reject allocation before calling the DDI; this is a strong causal
hypothesis, not yet a runtime-confirmed fix. Missing radio/check glyphs
in Image Options (clicking adjacent labels selects controls) is newly
reported. Keep it separate from the large canvas and filled-rectangle hang.

References: Microsoft Windows 3.0 DDK Device Driver Adaptation Guide,
sections 2.1.2 and 12.3.1 (https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/);
Norton, Writing Windows Device Drivers (1992), Appendix A, physical BITMAP,
p.192. DDK describes the RC_BITMAP64 flag and row-segmented DDB addressing.
No third-party source code or resources are included.

## Design

Logical surface capacity remains stride*height. For a validated huge DDB,
let payload=stride*bmScanSegment. For logical byte offset p, the selector
is base+(p/payload)*bmSegmentIndex; offset within that selector is
p%payload. This skips inter-segment fill bytes; a row never crosses a
segment. The mapping uses 32-bit arithmetic. Single-segment callbacks
retain their prior direct addressing; exactly 65536 bytes with offset
zero is now accepted. No shared raster/hardware changes. No new imports.
The existing memory-target gate and cursor/Enhanced infrastructure stay.

Conservative supported huge layout: one plane, 1/8bpp, positive signed
geometry and stride, correct logical plane bytes, zero base offset,
nonzero selector step divisible by 8, positive rows per segment, complete
rows, padding matching 65536-payload, final selector representable without
wrap. Unsigned WORD interpretation for scan count/step/fill. GDI owns and
supplies the locked memory/selectors; arithmetic validation does not prove
actual descriptor validity or rights. Nonzero-base huge layouts and other
formats remain unsupported pending evidence. A four-record success budget
logs HUGE BITMAP header geometry/step/scans/fill; rejects retain the prior
budget, code 0009 now denotes inconsistent segmented layout and 000A
selector wrap. Code 0006 applies only to oversized nonsegmented headers.

Advertise RC_BITMAP64 after implementing this address adapter. Expected
GDIINFO RASTER=0199. DeviceBitmap/RC_DEVBITS unchanged. DIB band transfer to
huge DDB tested, but raw DIB buffers spanning segments still request GDI
fallback; no new StretchBlt, memory Pixel or memory ScanLR support. No
new performance optimization; large bitmaps use per-byte division and
may be slow. Optimize after correctness, preserving small bitmap path.

## Validation

Host C89 test-all PASS after clean and resumed run (initial clean build
was interrupted at last target by tool timeout; subsequent full run PASS).
Exact 64KiB, 256x257, 640x480 (five selectors), invalid header/fill/step,
selector overflow, logical bounds, packed monochrome, full white fill,
padding sentinels and overlapping cross-segment copy tested. Real palddi.c
BitBlt and DeviceBitmapBits wrappers compiled with host synthetic selectors
in normal and boottrace variants: white fill of 320x240, overlap, bottom-up
DIB band round-trip across segment boundary, guard padding untouched.
Native Watcom compiler and 86Box unavailable in assistant environment.
Native build, descriptor behavior, performance and runtime remain pending.

## User test

Overlay on v0098, verify checksums, clean host test-all, build and bind
PALWIN31 as in v0097-baseline.md. Keep all INI authorization/defaults.
Copy new resource-bound binary into VM, use snapshot. Standard WIN /S
first, check Calculator/Clock minimize/maximize/restore then close both.
Paint: note initial canvas and warning, resize 256x257 then 320x240
(and optionally 640x480). Do not test filled rectangles yet. Exit and
save PALBOOT.TXT. Expect RASTER=0199 and hopefully HUGE BITMAP lines if
GDI dispatches these operations to the driver. Repeat in Enhanced WIN /B
only if Standard has no new freeze/corruption. Save separate logs and
report sizes/appearance. Stop on a hang or GPF and preserve log before
restoring VM. Roll back to v0098 driver if needed. Next diagnose any
remaining canvas failure or, if resolved, tackle the rectangle hang.
