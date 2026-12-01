# v0112 — Full-width raster operations

## Scope

After the v0111 native smoke test (PALBOOT 20261201-230453: successful
Enhanced startup, drawing traffic, patterned brushes, cursor zero mask
mismatches and normal shutdown), extend the shared GDI raster operations.
No driver entry-point or GDI wire structure changes, new mode, palette
mapping, or DDI depth advertisement. Native Watcom/86Box not available
in host environment. Visual correctness is not established by a log alone.

## Contracts

`rg_gdi_rop2_pixel` takes GDI ROP2 1..16, physical pen, destination,
and destination storage mask. Invalid ROP2 returns masked destination.
`rg_gdi_rop3_pixel` uses the low eight truth-table bits and physical
pattern/source/destination plus mask. Index = (P<<2)|(S<<1)|D for each
bit. Evaluate two binary truth tables with bitwise minterms, then select
by pattern bits. Mask the result. The former byte APIs are wrappers.
`rgfx` raw binary renderer remains independent of GDI and retains its
existing full-width binary operation and accelerated row paths.

The surface pixel table supplies the storage mask (1/2/4/8/16/24/32 bits).
As in v0111, RGB555 padding and XRGB8888 high byte are raw storage bits;
ARGB8888 is bitwise, not alpha blending. No RGB conversion occurs here.
Use rg_pixel (unsigned long, at least 32 bits), not unsigned int (16 bits
on Watcom), for physical operands. No signed arithmetic or shifts by 32.

The solid-pattern GDI bridge now supports all 256 ROP3 codes on matching
formats, including all ten current semantic formats. Source-independent
operations use existing fill/pixel overrides, and binary reductions use
existing hardware blit overrides. The generic ternary loop preserves
joint clipping and overlap direction. Actual distinct semantic formats
with equal storage widths remain incompatible unless explicitly translated.
For legacy INDEX1/INDEX8 retain prior color-argument validation and
monochrome expansion/compare semantics. Other same-format transfers do
not use text/background color arguments. Cross-format transfers remain
restricted to INDEX1/INDEX8. Identical backing stores must be represented
by the same RG_Device, as previously required.

Existing tile and Output paths use the full-width ROP evaluator but are
still restricted to INDEX1/INDEX8; physical object fields and tile storage
must be widened in the next phase. Text and cursor generalization and
cross-format RGB/palette translation are not done. Do not interpret raw
format support as an available native Windows mode. Hatch-pattern BitBlt
and non-8x8 bitmap brushes remain outstanding.

## Validation

Clean complete C89 host test-all PASS (106 PASS markers). New independent
bitwise oracle comparisons: 917504 ROP3, 57344 ROP2 across seven storage
masks; existing 1048576 byte ROP3 comparisons pass. 25600 actual solid
ROP3 blits cover all ten formats, two memory-access routes (flat and
callback-backed), five pattern/geometry configurations including overlap,
clipping, full-buffer comparison including row padding and packed neighbors.
Retain existing 1/8bpp four-depth-pair and hardware override tests. Reject
unsupported cross-format RGB555/RGB565 before writes. Source-free fills
and out-of-range pattern rejection tested. Full suite includes Win16
wrapper, patterned brush, huge DDB/DIB, cursor and text regressions.
The callback tests use ordinary byte arrays, not actual Win16 selectors;
prior v0111 banked-storage tests remain in the full suite.

Next: native build and brief Enhanced smoke test (one colored shape and
text, optionally check a checkbox); no Standard or VGA retest. Future
object stage should distinguish portable physical colors from Win16
object storage constraints. Preserve shared algorithms and optional
specialized fast paths. Performance remains deferred.
