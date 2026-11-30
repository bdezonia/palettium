# v0100 — Paint cursor investigation

## Runtime evidence from v0099

User reports Paint works well in Standard and Enhanced. Large canvas fix
validated: both logs report GDIINFO RASTER=0199 and real huge DDBs.
Standard: 330x221, stride 330, scan count 198, fill 196, selector step 8;
256x257, stride 256, scan count 256, fill 0, selector step 8.
Enhanced: 640x480, stride 640, scan count 102, fill 256, selector step 8.
Both terminate normally. Enhanced permissions balanced 009E/009E, hook
removal success, BIOS restore return. BOOTLOG reports display, GDI and
USER initialization success. Neither PALBOOT log shows bitmap rejections.
Standard filled rectangles tested inadvertently: no hang, outline color
possibly incorrect (not confirmed). Enhanced rectangles not separately
confirmed. Paint cursor disappears over canvas; mode-specific reproduction
not yet independently documented. Radio/check glyphs still unverified;
TEXT FAIL REASON=0004 still occurs. Do not conflate these defects.

## Diagnostic design

Previous cursor snapshot only contains most recently accepted shape (typically
arrow after Paint closes); zero rejection and mismatch counts do not establish
that a drawing-tool shape has any nontransparent pixels. v0100 retains the
first 16 distinct accepted shape signatures per published screen binding.
Key: six header words, mask population counts, 32-bit FNV-1a hash of raw
mask bytes including padding. Hash collision theoretically possible; padding
variation may split otherwise equivalent shapes. Counts saturate at FFFF.
Overflow counts accepted calls not represented once table is full, not
number of unique discarded shapes. For each record, log dimensions, hotspot,
color metadata, raw BLACK/WHITE/TRANSPARENT/INVERT counts, call count,
immediate compositor visible flag count, scan-hidden count and maximum
mask mismatch. Visible flag is not proof of a visible pixel on screen;
it may represent an entirely transparent shape or deferred composition.
Null/rejected calls remain in existing session counters.

Record only from accepted SetCursor after existing check; no file I/O or
new calls from MoveCursor or CheckCursor. Existing mask measurement remains;
new per-shape hashing adds small SetCursor overhead and resident storage.
Dump at existing forced shutdown snapshot, even with RenderTrace=0.
No rendering, capability, timing/interrupt mailbox, bank, shared raster or
hardware changes. Diagnostic, not a cursor fix. Native code/stack/segment
size and 86Box behavior not validated here.

Host test-all PASS (C89); actual SetCursor wrappers verify duplicate count,
inverse shape rendering, same-population different mask signatures, history
trace emission and capacity/overflow behavior. No Watcom or VM available.

## Runtime test

Apply v0100 on v0099; verify checksums; standard build/bind/audits from
v0097-baseline.md. Preserve authorization gates and defaults. Copy driver.
Start Standard WIN /S. Move pointer from Paint toolbar to canvas and back
with pencil, brush, and rectangle tools, pausing and moving over canvas.
Record which tool cursors are missing, if arrow returns outside canvas,
and whether missing with a small 128x128 image too. Close Paint and exit
Windows; save PALBOOT.TXT. Expect CURSOR HISTORY COUNT and SHAPE records.
Repeat briefly in Enhanced WIN /B, including window-control smoke test, if
Standard remains stable. Save second log. No need for exhaustive shape or
rectangle testing. Keep current INI; no RenderTrace=1. If all masks are
reasonable and visibility deferral suspicious, next isolate CursorScanBatch
using existing setting, without altering mailbox/timer. If transparent
masks, trace GDI monochrome generation paths. Performance optimization
remains planned after correctness, including efficient huge DDB access.
