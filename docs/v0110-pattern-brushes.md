# v0110 — Bitmap-pattern brush support and simpler native builds

Incremental over v0109. v0109 native text-only BARRY3.BMP still has
black/white pixels rather than red. Corrected PALBOOT(20261201-072611).TXT
lines 211–220 show red/cyan solid brushes realized on a mono DDB,
black/white physical AND logical text colors on that DDB, rejected
BS_PATTERN requests (style 3), and E2 mono-source ternary BitBlt. GDI
may intentionally render a monochrome text mask before color composition.
The mask renderer cannot infer final desired colors from its inputs.
Patterned brushes are a confirmed DDI coverage gap, a plausible contributor
to the text defect, not yet a proven cause. No application-specific fix.

Implement owned 8x8 bitmap-pattern tiles in common RG_Brush (80 bytes,
previously 14; private GDI-allocated representation, all users rebuild).
RealizeObject reads lbColor as a FAR pointer to a PBITMAP for BS_PATTERN,
not RGB. Size query returns storage requirement without dereferencing the
bitmap. Actual realization accepts memory 8x8 one-plane 1 or 8bpp tiles;
rejects unsupported formats, validates header and single-selector bits
range with existing KERNEL IsBadHugeReadPtr, snapshots 64 pixels. No
borrowed GDI pointer survives realization. Pattern origin is anchored to
passed POINT by value; no selector dereference of POINT. Non-pattern
brush initialization zeroes added fields. For mono tiles, use DRAWMODE
foreground/background at draw time, zero maps to foreground and one to
background; monochrome targets accept native 0/1 or FF white. Color tile
on mono uses existing independent object RGB-to-mono rule. Retain existing
solid paths and hatch Output semantics. Common tiled ROP3 uses clipped
pixel dispatch, mono/color source conversion, alias direction, and all
truth tables; rectangle and scanline Output repeat the same tile. No
ET4000-specific logic. Hatch BitBlt, other pattern dimensions/depths and
native palette translation behavior remain outside this checkpoint.

DDK basis: https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/
sections 2.4.3–2.4.4 and 12.2.8; also
https://dos-help.soulsphere.org/ddag31qh.hlp/RealizeObject.html.
New deduplicated DRAW TILE kind 6 records target, bitmap type, width,
height, stride, planes/depth combined for validated header. DRAW BLT final
operand FFFE indicates a tile. Existing logical text trace stays on.

Validation: C89 Makefile.win31text normal/traced wrappers and syntax check
passed; new actual RealizeObject/BitBlt/Output fixture verifies mono/color
tiles, source snapshot, origin, dynamic colors, refusal of wrong geometry,
all 256 ROP3 for varying 8bpp source/pattern/dest, E2 mono-source colored
pattern into 300x300 DDB across segment boundary. Prior solid 256 ROP3
four depth pairs, banked screen and object/hatch/21504 rectangle tests pass
(Makefile.gdiblt, Makefile.screen17, win31-objects-test). Full project-wide
suite and Watcom/86Box not run. Host tests do not emulate native FAR ABI.

New optional tools/build-palwin31-complete.sh accepts donor path and
runs build, resource extraction, binding and three audits with set -eu.
Shell syntax checked; actual Watcom execution pending. Does not copy files
into VM or change SYSTEM.INI. Next native test Enhanced only, text on a
black canvas with red FG/cyan BG. Save a new BMP, exit, copy new BMP and
PALBOOT together. No additional VGA or geometry tests required for now.
