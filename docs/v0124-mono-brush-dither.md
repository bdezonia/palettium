# v0124: Preserve logical solid brush shades on monochrome destinations

## Evidence

v0123 native Watcom map: primary code 0xfa46 bytes, second code segment
0x0c69 bytes (PALDIAG_TEXT and PALHOOK_CODE), DGROUP 0x5f14 bytes;
KERNEL-only imports. Enhanced native A/B sessions both report OP TRACE ON
and normal shutdown. A has 1063 BitBlt calls, B has 1643. Only B has 608
successful E2 screen<-mono BitBlt calls with brush; no dropped signatures.
Geometry fields 0020/0020 are profiler buckets (9..32), not exact sizes.
Both sessions issue one Pixel read and no Pixel writes. See evidence files.

User-supplied Windows 3.10 PBRUSH.EXE SHA256:
425a5c38bd24fcb2733304579ba8d9880c9c0d1194a95b3783568d262b974ca8
NE code segment 5, offset 0x65: GDI ordinal 34 (BitBlt), arguments
include DWORD 0x00E20746, mono DC at DS:0x0d70, source x/y zero.
The mouse handler in this segment accepts WM_LBUTTONDOWN/DBLCLK; at
0x115 GDI ordinal 48 creates a one-plane one-bit bitmap, 0x145 PatBlt
clears it black, 0x150 and 0x161 GetStockObject select NULL_PEN (8) and
DKGRAY_BRUSH (3); 0x17c GDI ordinal 24 draws Ellipse into the mask.
A new 8x8 color pattern brush is prepared for E2. The B trace confirms
RGB 0x00404040 realized as solid physical index 0 on mono and scanline
Output uses that brush. Therefore the current nearest-color policy can
produce an entirely black mask. With E2 = S ? P : D, black source
expanded to 0 leaves destination unchanged. The application binary is
not distributed in this patch. The native mask contents were not sampled;
this is a strong candidate explanation, not confirmed native repair.

Reference: Windows 3.1 DDK RealizeObject documents dithered brush color
approximation and draw-time colors for bitmap patterns:
https://dos-help.soulsphere.org/ddag31qh.hlp/RealizeObject.html

## Implementation

Preserve original logical RGB on Win16 SOLID brush realization in its
otherwise unused tile[0] word (tag 0x01000000; no structure size change).
For native INDEX1 destination only, resolve local copies of these brushes
in the adapter into an ordered 8x8 physical black/white tile using 65
coverage levels. Intensity is equal-channel mean, consistent with prior
mono ColorInfo, not colorimetric luminance or exact MS VGA dither.
Black/white and rounded endpoint shades use existing solid paths; explicit
indexed/raw solids use existing nearest-bit conversion. Pens, hatch brushes,
explicit bitmap-pattern semantics and color output are unchanged. Use the
same adapter helper for Output and BitBlt; physical dither bypasses logical
mono-pattern DRAWMODE substitution. Color rendering keeps existing solid
palette mapping even if GDI reuses a brush across targets. Origin uses
existing physical pattern convention. No changes to shared pixel/ROP
architecture, layouts, driver memory model, hardware or cursor hooks.

## Tests

Host DDI replay: black clear, dark-gray brush scanlines, 16/64 active
mask pixels, red and white E2 transfer to screen preserving all other
pixels, guard/padding preservation, equivalent PATCOPY, 50% shade with
nonzero origin and split spans, cached brush reused on color destination.
The new replay fails on original v0123 (n==16 assertion) and passes both
trace-enabled and quiet host variants. Existing cursor mask tests pass.
All 256 grayscale values checked for coverage, phase and endpoint policy;
explicit white palette index checked. Host suite and targeted final object
suite pass. Native Watcom code size, ABI and runtime remain pending.

## Native validation

Overlay v0124 on v0123, verify SHA256, run test-all and complete build.
Keep v0123 (or v0121) driver as fallback. Enhanced only; leave PixelTrace
and OpTrace enabled for this test. Test white/red spray on black, ordinary
pencil, black/white cursor visibility, radio/check controls and small flood
fill. Exit normally; send PALBOOT.TXT and PALWIN31.map. Main code segment
was 1466 bytes below limit; new code should be modest but actual size is
not yet measured. If spray still fails, trace source mask bits and resolved
pattern contents before further renderer changes. Disable optional tracing
after successful validation. No change to Standard-mode test policy.
