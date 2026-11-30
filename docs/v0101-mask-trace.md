# v0101 — Trace small bitmap operations upstream of cursor composition

## v0100 runtime evidence

Paint tool cursor disappears in both Windows modes and small/large canvas
configurations; paint roller visible on one 128x128 trial. Standard history
8 distinct shapes, Enhanced 11. Both contain two all-transparent shapes
(hash 20944D45, 1024 transparent pixels, hotspots 0,0 and 16,16).
Other shapes include nontransparent and XOR-only masks (34 inversion pixels
in both modes, 27 and 167 additionally in Enhanced). All accepted shapes
reported immediate compositor visible state, zero mask mismatches, zero
rejections, zero scanline deferrals and zero history overflow. Normal shutdown
and BIOS restore in both, balanced Enhanced repaint permissions 0058/0058.
GDIINFO RASTER=0199 retained. Text error 0004 persists.

Transparent input masks are established, but they may be intentionally empty
if Paint draws its own preview. Shape identities are not yet tied to tools.
Do not force a visible substitute cursor, alter cursor timing, or assume the
all-transparent mask is a GDI conversion bug. The historical DDK explicitly
mentions PaintBrush XOR-only crosshair cursors:
https://dos-help.soulsphere.org/ddag31qh.hlp/dispmouse.html
The current mixed-depth SRCCOPY conversion follows the documented background
matching rule:
https://dos-help.soulsphere.org/ddag31qh.hlp/BitBlt.html

## v0101 diagnostic scope

Retain cursor history and the existing compositor, capabilities, bitmap
validation and actual raster operations. Add independent bounded tracing of
BitBlt, DeviceBitmapBits and Output involving small memory bitmaps (both
dimensions <=64). No new file I/O in mouse callbacks; task-time logging
uses the existing boottrace facility. PALWIN31 defaults MaskTrace=1 for
this checkpoint; optional MaskTrace=0 restores quiet mode. RenderTrace=0
and all other defaults unchanged. First 192 selected calls per published
binding; dropped count saturates. No reads from screen VRAM, huge bitmaps or
ignored source operands. For bit counts/hash, require validated ordinary
bitmap and <=4096 bytes. Unvalidated bitmap headers can be logged without
reading their storage. Counts include row padding, not just logical pixels.
FAR arithmetic guards do not prove selector validity; GDI owns memory.

All MASK record values are hexadecimal WORDs in this order:
- MASK BLT: operation number, ROP3, dx, dy, sx, sy, width, height, brush present.
- MASK MODE: operation number, background low/high, foreground low/high;
  for traced small-to-small mixed depth BitBlt with a supplied DRAWMODE.
- MASK DIB: operation number, get flag, starting scan, scan count, DIB bpp;
  detailed existing DIB trace prints palette table/map when applicable.
- MASK OUTPUT: operation number, style, count, pen present, brush present.
- MASK SRC / BEFORE / AFTER: operation number, width, height, bpp, stride,
  bits selector, offset, validation reason, nonzero byte count, set bit count,
  FNV-1a hash high and low words. FFFF counts and zero hash mean unsampled.
- MASK RESULT: operation number, native DDI return word.
- MASK TRACE EVENTS / DROPPED: logged / omitted matching operations.
- SHAPE FIRST/LAST MASK OP: most recent logged operation at first/last
  accepted occurrence of each cursor signature. Zero if no operation yet;
  capped at 192, so no time correlation after budget saturation.

An exact raw hash match is useful for a 32x64 DDB containing the two masks
in wire order without extra padding, but does not prove allocation identity.
Chronological proximity alone does not prove causation. The filter may miss
larger intermediate bitmaps, GDI internal operations, screen-only preview
rendering, or other entry points; in that case use a focused native probe.
Trace reads and DOS file I/O can affect task timing; additional stack/code
size not native-validated. No drawing logic changes or claim of a cursor fix.

## Validation and runtime test

Host C89 test-all PASS. Actual wrapper tests cover exact cursor hash,
trace-on copy, DIB upload, failed Output, ignored source, budget exhaustion,
quiet switch, large DDB exclusion and both mode profiles. No Open Watcom or
86Box available here; native ABI, selector behavior and residency remain
unverified. Apply on v0100, verify checksums, build/bind/audit as in
v0097-baseline.md, keep rollback v0099/v0100 binary. Copy driver to VM.
Use Standard WIN /S only for first diagnostic run. Open Paint directly;
select pencil, move into canvas and out; select paint roller and repeat;
select rectangle and repeat. No drawing required. Note visibility, close
Paint, exit Windows normally, save PALBOOT.TXT. No need to test all sizes
or repeat in Enhanced unless a new mode-specific problem appears. If new
hang/corruption, revert or set MaskTrace=0 and report it.

Remaining: missing radio/check glyphs, possible outline color, nonfatal
text failure 0004, verify Enhanced filled rectangles later. Resume shared
rendering performance work once compatibility is stable. No hardware or
other OS adapter changes.
