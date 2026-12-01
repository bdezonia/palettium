# v0106 — Huge raw DIB buffers

Apply over v0105. Native v0105 log PALBOOT(20261201-054417).TXT,
lines 166–169: get=1, start=0, scans=400, 300x400 8bpp DDB,
DIB depth 8, bytes=0x0001D4C0 (120000), far offset zero,
single-segment fit false, return FFFF. TEST.BMP is 300x400 8bpp
with only indices 0 and 1 (89017 black and 30983 white pixels).
The driver refuses the full transfer; GDI fallback and its palette
construction are not independently verified. This is distinct from
missing drawing primitives and text color behavior.

The DDB has 218 complete 300-byte rows per selector (136 padding
bytes); raw DIB rows instead form a continuous byte stream with
DWORD row alignment. Use separate addressing for raw DIBs. On
Windows 3.1 protected mode (Standard and Enhanced), use the selector
spacing of 8; real mode is not supported. Reject selector arithmetic
wrap and require KERNEL IsBadHugeWritePtr / IsBadHugeReadPtr to
validate the entire large buffer before access. Ordinary far buffers
retain their existing path. This adds task-time KERNEL calls only for
large transfers; native compiler/link and actual selector checks are
pending. No GDI or USER import intended. The Win16 adapter uses
explicit far-pointer mapping, not the DDB's bmSegmentIndex or padding.
Applies to uncompressed indexed 1/4/8bpp DIBs; no new formats.
No change to palette mappings, shared raster, hardware, cursor,
mode initialization, or capability flags. SaveTrace remains enabled.
SAVE BUFFER fit field still means single-segment fit, not acceptance.

References: Microsoft Windows 3.0 DDK Adaptation Guide section 3.4.1
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/ ;
https://devblogs.microsoft.com/oldnewthing/20171113-00/?p=97386 ;
https://library.thedatadungeon.com/msdn-1998-06/techart/html/msdn_sprites.content.htm

Host regression: actual wrapper, with simulated selector mapping and
range validation, checks full 120000-byte export/import with all 256
indices, offset zero and nonzero, packed 4bpp export with padding,
invalid range, real-mode rejection, selector wrap, guard bytes and DDB
padding. Targeted win31text suite passed in trace and quiet builds.
Full clean host suite reached native-independent export audit before
execution timeout; do not claim a completed full run unless confirmed.
Native Watcom and 86Box unavailable here.

Enhanced mode only: repeat the same 300x400 red/black/white save,
send BMP and PALBOOT.TXT. Expect SAVE RESULT for the 400-scan transfer
0190, with matching source/output index bitsets. If color is still
missing, inspect palette construction next. Remaining drawing defects
and performance work remain on the roadmap.
