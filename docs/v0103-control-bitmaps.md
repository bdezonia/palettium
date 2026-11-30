# v0103: Control bitmap investigation

## Native v0102 evidence

User reports all tested Paint cursors work, Calculator and Clock fine,
radio buttons and checkboxes still missing. Standard mode only; v0102
Enhanced validation pending. PALBOOT(20261130-034637).TXT confirms:
PATINVERT 008E has white brush physical FF, mono bit 1; zero mask gains
six pixels. Output 0092/0093/0094 with white pen and ROP2 XOR (7) changes
mask from zero to 16, 30, then 66 set bits. History has 11 distinct shapes,
none entirely transparent, no mask mismatches or rejected shapes. Normal
BIOS restore. Retain the v0102 renderer. Do not alter timer/mailbox or
huge bitmap support. Large canvas fixed in v0099 both modes. Filled
rectangle hang no longer reproduced in Standard; outline color unconfirmed.
Text failure 0004 remains; shared performance work remains planned.

## Missing control glyphs

Historical KB Q67709 describes OBM_CHECKBOXES (four columns and three
rows). VGA resource is 56x39 at 1bpp (14x13 cell dimensions).
References:
https://www.betaarchive.com/wiki/index.php?title=Microsoft_KB_Archive%2F67709
https://libwinui.com/background/themes/win3x/
https://dos-help.soulsphere.org/ddag31qh.hlp/BitBlt.html

Native trace DIB 0009: 56x39 1bpp source, stride 8, nonzero output,
return 39. Likely OBM_CHECKBOXES, not independently identified by its
resource ID. Trace 0033–0036 copies portions to increasing X offsets
(42,98,154,210), suggesting USER constructs a larger atlas. The old
MaskTrace only samples DDBs with both dimensions <=64 and its 192-event
budget was exhausted (84 dropped). It cannot establish how the glyph
cells are painted. Resource absence less likely, but resource format,
color translation, unsupported ROP3 and other causes remain possible.
Do not change ROP behavior without runtime evidence.

## Diagnostics

Change only diagnostic paths in palddi.c. New ControlTrace defaults on
for unified PALWIN31; old MaskTrace now defaults off. Explicit profile
keys still override both. ControlTrace=0 disables the new trace; leave
RenderTrace=0. Separate 256-event budget, reset on publication. Select
BitBlt with width 7..256 and height 12..15 inclusive, including 14x13
cells and short atlas strips; other operations may be missed. Log at
ordinary task time, never from mouse interrupts. No additional screen
reads or writes. Record signed coordinates as hex 16-bit words on Win16.

Records, all hexadecimal:

* CTRL BLT: serial, ROP3 code, dx,dy,sx,sy,w,h,brush present.
* CTRL SRC / CTRL DST / CTRL AFTER: serial, kind (0 absent/ignored,
  1 memory header, 2 screen, 3 unrecognized), width,height,bpp,stride,
  bitmap validation reason, count nonzero pixels,min,max,hash high,low.
  FFFF means unavailable, including screen, invalid, huge or out-of-bounds
  samples. Hash is FNV-1a over logical pixel values in the requested
  rectangle, excluding padding, not the whole bitmap. No sampling of
  huge storage or unvalidated bitmaps. Only sample fully contained regions.
* CTRL MODE: serial,bg low,high,fg low,high,bkMode (only validated mixed
  memory/screen depth operands and range-fitting DRAWMODE).
* CTRL RESULT: serial, DDI result.
* CONTROL TRACE EVENTS / DROPPED at shutdown.

An ignored source is never sampled. No changes to capability flags,
rendering, palette, object layout, cursor behavior, shared code, chipset
backend or mode switching. This is diagnosis only, not a glyph fix.
Native timing and additional task-side stack usage not validated; tracing
can perturb performance. The geometry filter and bounded budget can miss
calls; lack of an event is not proof GDI made no request.

## Validation and runtime

Clean host test-all PASS. Actual Win16 wrapper regression exercises
14x13 glyph from a 128x13 mono atlas at non-byte-aligned x=14, screen
transfer with distinct text/background, memory transfer and exact region
hash matching, refusal of unsupported ROP, ignored source, budget and
trace disable. Unified profile tests check defaults and overrides.
Open Watcom and 86Box unavailable here; native ABI, build and runtime
pending. Keep v0102 binary. Build/bind as in v0097-baseline.md.

Standard: launch Paint directly, open Image Options, click radio labels
and any checkbox labels several times; note whether controls have visible
outlines, check/dot, or are completely blank. Close dialog, reopen it,
exit Paint/Windows normally, save PALBOOT.TXT. Do not spend time drawing.
If stable, a short Enhanced smoke test of visible drawing cursors is
useful to validate v0102 correction in that mode; save separate log.
