# v0122 — Aggregate DDI operation trace

## Native v0121 evidence

Both Enhanced sessions report GDIINFO POLYGONALS=000A. Paintbrush session
has one screen Pixel read, zero Pixel writes, 480 ScanLR calls without
failures. The PALPIX session has 2 writes and 5 reads on each of ordinary
and huge 8bpp DDBs, no failures. Red=F9, white=FF, untouched neighbor=00,
WHITENESS PatBlt=FF. Huge writes at y=238 reach the second selector.
Driver-level dispatch and physical readback confirmed; actual PALPIX dialog
values (public API return COLORREFs) were not supplied. Both sessions restore
BIOS mode normally and have zero cursor rejects/mismatches. v0121 is a
working baseline for these exercised operations, not a spray fix.

The Paint session has 1139 scanline Output calls, 85
polyline calls; 0x44=68 hint calls, 0x6E3=1763 BitBlt calls. These totals
include startup, ordinary drawing, flood fill and shutdown. Existing color
trace deduplicates signatures and omits geometry and call multiplicity, so
it cannot identify the spray's actual DDI route. Do not attribute those
calls to spray alone. No further speculative raster/capability change.

## Diagnostic-only patch

`OpTrace=1` enables task-side aggregation for BitBlt, Output and
DeviceBitmapBits. Exact keys (no hash collisions), 96 slots per kind,
16-bit saturating counts. Roughly 5 KiB of static driver storage; native
segment size and timing need Watcom/runtime validation. No per-operation
file I/O or pixel sampling, no IRQ work. Tables reset on publication; dump
at normal shutdown. Disabled by default. Failure keys deliberately do not
inspect operand pointers; successful calls use already-validated headers.
Ignored source is never inspected. No changes to shared rendering, cursor,
capabilities, hardware, palette or native drawing return values.

All record fields hexadecimal. `OP COUNT kind k0 k1 k2 k3 k4 k5 k6 k7 calls`:

* kind 0 BitBlt: dest, source (0 ignored), ROP3, width bucket, height
  bucket, brush present, reserved 0, BOOL result.
* kind 1 Output: dest, style, ROP2, POINT count bucket, min/max nominal
  scan span lengths or polyline major-axis lengths (rectangle width/height),
  pen/brush presence bits 1/2, WORD result. Hints and failed calls have
  unavailable geometry/ROP. Coordinates are not recorded. Zero-length
  geometry is distinct from one-pixel geometry. Geometry is before clipping;
  these are requests, not a count of changed pixels.
* kind 2 DeviceBitmapBits: dest, get, reserved FFFF, start and scan count
  buckets, data and translate presence, result class (0 failure, FFFF
  unsupported, 1 result equals requested scans, 2 other positive result).

Target classes reuse DRAW traces: 0100 screen, 0001/0008 memory depth,
0201/0208 large geometry (both dimensions >=128, not proof of huge storage),
FFFF unavailable. Bucket upper edges: 0, 1, 8, 32, 128, 129 (>128), FFFF
negative/unavailable. `OP COVERAGE kind used dropped` reports capacity
loss. Saturated counts are lower bounds. Failure result does not prove a
visible error because GDI may simulate. No activity outside these three
DDIs is attributed to these records; direct GDI memory access could bypass
all three. If no differential appears, inspect the actual PBRUSH binary's
GDI imports/call paths and consider a stock VGA comparison.

## Native test (Enhanced only)

Apply over v0121, verify manifest, run test-all, rebuild with
`sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv`, install new
PALWIN31.DRV; preserve v0121 fallback. Add OpTrace=1, keep PixelTrace=1,
leave other options alone. Two fresh Enhanced sessions, identical 320x240
color canvas, black background, same color selection and approximate mouse
movement. In A open Paint, prepare canvas, select white spray, move over
canvas without pressing, exit Paint/Windows normally. In B repeat, but hold
and move spray for several seconds. No other drawing beyond preparing the
canvas. Save separate PALBOOT logs A and B. Compare exact key counts and
coverage; do not infer absence where buckets overflow. If practical, save
sprayed BMP in a separate test to distinguish drawing from display failure.
Disable OpTrace and PixelTrace afterwards. No Standard-mode repeat needed.

## Host validation

Actual Win16 wrapper simulation exercises one-pixel blts, zero- and one-span
Output, error keys, DIB failure, exact count aggregation, table exhaustion,
saturation, quiet switch and summary encoding. Profile gate checks opt-in
and default. Complete host test-all exited zero (125 PASS messages).
Watcom/86Box unavailable here; no native fix claimed.
