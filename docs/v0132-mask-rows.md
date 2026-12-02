# v0132 — packed fill and binary mono mask rows

## Evidence

v0131 native build and runtime passed. The user clarified the initially
repeated boot log was an old log, not an old installed driver. Corrected
native logs confirm no point failures or cursor rejects/mismatches and
normal shutdown. Lasso selection remains very slow, rectangular selection
may be a little better. OpTrace enabled in the later run: 1757 BitBlt,
3220 scanline Output, 77/31/5 distinct signatures and no drops. Whole-session
counts include startup and other UI work. 243 CC, 68 66, 19 22 (all mixed
mono/color), 3 E2 (mixed), 194 5A (192 to screen), 1135 F0. 927 scanline
Output calls into 1-bit DDBs with nominal spans >128 pixels, ROP2 COPY.
Dimension buckets are not exact sizes, and no elapsed times are collected.
The trace does not prove which individual operation is responsible for
most latency or why the outline is hard to see.

## Changes

The shared software pixel dispatch for INDEX1/2/4 now includes packed
row fills. Replicate the raw value into a byte; complete bytes are filled
through the existing byte-row helper, partial bytes preserve neighboring
pixels with a single read/modify/write each. Works for flat/callback
storage and masks the color to its storage depth. No change to the public
ABI or hardware override order. Text run traffic oracle now independently
counts full and partial bytes for default/explicit software fill routes,
retaining original per-pixel counts for pixel-only overrides.

For binary mixed mono/color BitBlt, retain joint clipping, original color
validation, same-format blit dispatch and custom pixel-hook route. On
software pixel route, validate starting coordinates and cache both row
addresses. Color-to-mono builds each packed destination byte once from
source comparisons and binary truth table, preserving bits outside the
requested span. Mono-to-color reads each packed source byte once; compute
unary ROP masks for each source bit up front. Skip identity outputs and
avoid reading the destination for constant outputs. Other output uses
selected raw row accessors. No cross-format reinterpretation. All eighteen
directed mono/nonmono format pairs and sixteen binary ROPs are supported;
this is not a special case for Paintbrush or ET4000. General nonuniform
ternary tile loops and PATINVERT remain unchanged. Block hooks from v0131
remain intact; this patch does not yet batch these mixed transfers into
block callbacks. Complete-byte fills reuse existing byte-row storage.

Illustrative exact callback-backed 300x300, x=3: packed 1bpp COPY fill
90000 reads/writes previously, now 600 reads and 11400 writes. Color-to-mono
COPY reads 90000 color bytes, 11400 destination bytes and writes 11400
packed bytes (previous packed writes required 90000 read/modify/writes).
For mono->INDEX8 ROP22 with fg=0, bg=255, one third of source bits set,
11400 source reads, zero destination reads, 30000 writes; previous scalar
route read/wrote all 90000 pixels. Those are exact test counts, not a
native timing claim. Other colors and truth tables may need destination
reads and writes. Existing block capability can be extended to these
paths later if measured useful.

LibMain now emits PALETTIUM BUILD v0132 after LIBMAIN OK. Update this
identifier for subsequent patches. No new imports.

## Tests and next steps

Host C89 test-all exit 0, 149 PASS messages (negative import-audit tests
intentionally report rejection of forbidden imports). Existing 18432
solid/tiled mono ROP3 and 576 binary cases, all 18 directed format pairs;
12003 text cases including exact callback traffic; new selection-sized
300x300 packed fill, mask generation, masked copy, padding, and custom
pixel override count tests. ASan/UBSan mono-format test passed.
Native Watcom/86Box not available here. v0131 has only 1133 primary code
bytes free (64403 used), secondary 6547, data 24412. New native code size
unknown; linker could exceed 64 KiB. If so, isolate cold routines rather
than change memory model globally. v0131 is native functional fallback.
Use Enhanced mode with OpTrace=0 for visual performance; compare lasso
selection/move/placement to rectangle selection. If outline remains hard
to see, compare with MS VGA and isolate PATINVERT/other outline routes
rather than assume mask speed explains it. No need to repeat map test
until rebuild. Keep scope on portable renderer rather than app-specific
patches.
