# v0102: Monochrome solid drawing objects

## Native evidence (v0101)

Standard mode remains usable. User tested pencil, roller, circle, rectangle,
and filled rectangle; only the roller cursor was visible. PALBOOT(20261130-032022).TXT
shows monochrome 32x32 mask initialization, successful PATINVERT 008E
with no changed bits, and successful Output 0092/0093/0094 (polylines and
rectangle) with no changed bits. Repeated instances occur later. The
corresponding cursor masks are all transparent. The trace ran to its 192
record cap and omitted 20 further operations. Static DIB cursor hashes
match some accepted cursor masks; no cursor mask decoder mismatches or
scan batching deferrals were logged. Do not change the compositor or
mode switching for this issue.

## Candidate fix

Realized RG_Pen/RG_Brush colors are INDEX8 palette indices even for mono
memory targets; the prior adapter converted them by comparison with
DRAWMODE.bkColor. This conflates an object's own color with the background
matching rule for color bitmap transfer. A white physical brush (255)
with mono background 1 became zero, so PATINVERT changed nothing. Solid
pen/brush colors are fixed by realization, rather than by DRAWMODE.
Historical references:
https://dos-help.soulsphere.org/ddag31qh.hlp/RealizeObject.html
https://dos-help.soulsphere.org/ddag31qh.hlp/BitBlt.html

Add pal_object_mono_color, converting an existing physical palette entry
using the same nearest black/white rule (sum RGB >=383) as the existing
mono ColorInfo. Use it for solid-pattern source-independent BitBlt and
Output pen/brush colors on INDEX1 targets, including opaque hatch
background. No change to physical object layouts, INDEX8 drawing, bitmap
color conversion, DIB transfer, text, Pixel, ScanLR, renderer, banking,
interrupts or native mode infrastructure. The nearest black/white choice
for arbitrary non-black/white colors is a policy, not a newly validated
native GDI contract. Physical palette index lookup preserves the existing
object model. Palette changes, cached dynamic colors and arbitrary GDI
object realization behavior still warrant native testing. This is a
candidate fix; v0101 logs did not capture actual pen/brush colors or ROP2.

Keep MaskTrace default enabled for one more milestone. New MASK OBJECT
record (hex words) = operation, pen palette index, pen mono bit, pen style,
brush foreground index, brush mono bit, brush style, ROP2, bkColor low,
bkColor high. FFFF = absent/unreadable/invalid. BitBlt omits DRAWMODE fields
because solid pattern operations no longer require them. Existing bounded
trace budget and shutdown cursor history unchanged. No interrupt logging.

## Tests

Host test-all passed. Actual DDI wrapper regression clears a 32x32 XOR mask,
uses white PATINVERT with bkColor=1, verifies six pixels change, checks
cancellation, draws lines and a rectangle, draws black with bkColor=0,
and passes generated AND/XOR data to SetCursor to check visible inversion
and restoration. Uses both mono and screen object realization. Repeating
new test with v0101 palddi.c fails at the first expected PATINVERT pixels;
new implementation passes. Trace operand values tested with trace on.
No Open Watcom or 86Box here; native build, ABI, timing and runtime pending.

## Runtime

Overlay v0102 on v0101, checksum, clean/test-all, build and bind as in
v0097 baseline. Preserve a v0099/v0101 known-working binary. Copy into VM.
Standard WIN /S: launch Paint, hover pencil, roller, circle, rectangle and
filled rectangle, then move out of canvas. Verify cursor remains visible
and drawing starts at expected position. Briefly test a large canvas and
Calculator/Clock window controls. Exit normally and save PALBOOT.TXT.
If good, repeat briefly in Enhanced WIN /B and save a separate log.
No SYSTEM.INI changes. MaskTrace can be disabled if diagnostics destabilize
runtime. Do not treat radio/check glyphs or outline color as resolved unless
actually observed; record them separately. Text failure 0004 and shared
performance optimization remain pending.
