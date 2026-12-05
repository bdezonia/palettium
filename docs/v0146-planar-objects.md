# v0146 — staged planar physical objects and geometry

## Scope and ABI

v0145 connects a staged mode-12 INDEX4 screen with small/huge
four-plane DDBs and mono DDBs through shared point and blit APIs.
v0146 extends the same resolver with pen, brush, pattern and Output
handling. No change to the common renderer, live INDEX8 implementation,
native build sources or mode capabilities; build marker only.

The cached pen/brush representations retain the existing pointer-free
RG_Pen (12-byte) and RG_Brush (276-byte) layout. They hold fixed16
physical display indices even when reused for monochrome DDB drawing.
The new pal_planar_objects module reuses shared physical constructors
and fixed16 ColorInfo; accepts literal RGB, not dynamic palette tags.
Nominal solid one-pixel pen and null styles follow existing policy.
Hollow brush ignores color; hatch background is a raw display nibble
not an RGB or logical palette index. Size queries and native far pointer
marshalling are not yet wired into RealizeObject.

The packed 12-byte near DRAWMODE prefix contains ROP2, background mode,
physical background DWORD and physical text DWORD, at offsets
0, 2, 4 and 8. Geometry checks ROP2 1..16 and bkMode 1..2. Transfer
routes only require used physical colors, not valid ROP2/bkMode fields.
Native code must copy the needed validated range; no native pointer
access here.

## Monochrome and pattern semantics

Cached solid logical RGB is retained in the unused first tile word
with the established PAL_SOLID_RGB_TAG, so nearest fixed16 conversion
does not discard intensity required for mono masks. At draw time,
pens and display-index hatch/bitmap colors reduce to nearest
black/white (sum >=383), not source-background equality. RGB solids
use the same 8x8 Bayer order and rounded intensity population as
v0124: sum of RGB times 64 divided by 765, rounded. Dark gray
(64,64,64) gives 16/64 white bits, rather than a lost spray mask.
Black/white endpoints become solid. Cached objects are never changed
by draw-time resolution.

An 8x8 memory DDB may be captured through the v0145 checked target
resolver into an owned 1-bit or 4-bit raw tile. No pointers retained;
no assumption of packed private Win16 4bpp DDB. Pattern phase is
negative brush origin modulo 8 (absolute destination coordinates);
hatch phase retains existing adapter convention. On a color target,
mono tile bit 0 selects DRAWMODE text, 1 background. On a mono
target mono tile colors use candidate raw 0/1, also accepting 15 as
white; fixed16 tile colors reduce by nearest B/W. This mono-target
wire choice requires native verification, as does private DDB layout.
Mixed color-to-mono *bitmap source* transfer still compares against
the physical source background; do not confuse that with object
color resolution. A dither tile created at resolution time is
already physical and never remapped by DRAWMODE.

## Routing and validation

A single internal BitBlt route preserves v0145 validation, alias
normalization, and ignored source/pattern operands. The cached-brush
entry point resolves used solid/pattern brushes then dispatches
rg_gdi_blit_pattern or rg_gdi_blit_tile; hatch/hollow BitBlt remains
unsupported. New staged Output accepts near POINT list 4 (scanlines),
6 (rectangle), 18 (polyline), optional clip. Shared renderer handles
ROP2, transparent/opaque hatch, half-open geometry and final-endpoint
exclusion. Preflight entire span list before writes. Native cursor
batching and DDI hints not implemented in this staged module.

New test coverage in actual staged screen fixture with independent
raw memory backing:
- All 16 exact RGB pens/brushes and nearest mono mapping, all 256
  grayscale solid dither populations, dark-gray phase, six hatches.
- Owned planar and mono 8x8 DDB tiles after backing storage changes.
- 2 tile formats x 9 ordered target pairs x 256 ROP3 codes x 6 pixels
  = 27,648 independent per-bit output comparisons. Full small DDB
  raw bytes compared on every transfer; cache immutability checked.
- Patterned ternary overlap across a huge selector boundary, clipped
  output of all three primitive types on all targets, transparent
  hatch and dark-gray mono PATCOPY, full raw memory checks.
- Invalid DRAWMODE, tile, header, geometry, logical color/background
  and malformed late spans fail without modifying output or memory.

This is host-stage validation, not actual Win16 DDI execution.
Next v0147: staged text, including ASCIIZ/font read boundary, logical
versus physical colors and opaque rectangles, then cursor and DIB.
Keep actual native code placement and VDD lifecycle gated until
complete. v0136 is native fallback with only 1409 primary bytes
free; no native rebuild/retest required for this step.
