# v0128: Shared software glyph row dispatch

## Objective
Reduce work in raster-font rendering, especially menus and dialog text.
Native v0127 is stable: user reports slightly faster fills and normal
cursors. Map primary free space 3468 bytes. Do not equate operation counts
with elapsed times; the native test workloads were different.

## Change
`rg_gdi_text_glyph` already clips each glyph and coalesces adjacent set
bits into horizontal runs. Previously each run sent to the default
software fill repeated rectangle clipping and row multiplication, and
formats without a specialized row fill repeated per-pixel validation and
address calculation. Now the default software route checks initialized
storage once, caches the raw storage operation table and advances the
clipped destination row offset by stride. Each nonempty clipped run
uses the existing `fill_row` accelerator when present, otherwise the
format's raw `put` method. The latter preserves packed-pixel neighbors
through the existing read-modify-write operation. No new storage or
hardware assumptions. No pixel-access override is bypassed: explicit
fill wins, a custom pixel override suppresses the default fill, and
pixel-only/fill-only fallbacks retain the original behavior. The font
callback must remain valid and the target must remain initialized and
stable for the call, as before. Source column-major byte offsets are
advanced by glyph height, avoiding per-byte multiplication. The same
visible bytes are read in the same order. Background rectangle fills
are unchanged. No code segmentation or Win16 interface change.

## Validation
Full host regression suite exit 0, 137 PASS messages. Text reference
12003 cases, ten formats, linear/callback routes, five override modes,
clipped and empty regions, extreme coordinates, four glyph patterns,
exact source reads, exact raw callback reads and writes, full buffer
comparison including padding. Existing native-shaped text and spray
replay pass. The optimization reduces invariant work; no controlled
speed measurement or native compilation has been performed here.

## Native check
Apply over v0127. Build and verify the map; primary space is limited.
Keep optional diagnostics off and other settings unchanged. Enhanced
mode: compare menu drop-downs, File Manager lists, Notepad text,
and Paintbrush text on the canvas. Look for missing/misplaced glyphs,
incorrect text/background colors, clipped letters and cursor artifacts.
Report perceived speed, boot log and map. v0127 is fallback.
