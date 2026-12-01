# v0111 — Per-surface pixel-format dispatch

## Baseline and intent

v0110 is the native Enhanced-mode Paint compatibility baseline (correct
large BMP export, pen outlines and red text on black; PALBOOT 20261201-074806).
The user requested generalization before major performance optimization.
No Windows capability or hardware mode is added at this checkpoint.

## Interface

Each RG_Surface stores `const RG_PixelOps *pixel_ops`, selected by
`rg_init` or `rg_init_vram`. Seven static immutable storage tables serve
all ten existing formats. Identical storage widths share the table, but
semantic format identity remains separate (INDEX16, RGB555 and RGB565
are not interchangeable colors). A mode change reinitializes the screen;
other surfaces are unaffected. Do not directly mutate the format field.

The raw get/put functions receive RG_Device*, a byte offset for the row,
and a pixel index x from that row's left edge. The typed device argument
avoids an unsafe cast and carries the existing opaque vram_context; no
self-reference is stored. Low-level format callbacks are internal,
preclipped operations. Public rg_get_pixel/rg_put_pixel retain bounds
checks, return convention, and the historical storage mask. Packed
1/2/4-bit storage is MSB-first with neighbor-preserving RMW; 8/16/24/32
is little-endian. Offset multiplication is promoted to rg_offset.
The storage masks include RGB555's unused high bit and XRGB8888's high
byte, as before. Do not infer alpha/color semantics from that mask.

Existing byte-level storage callbacks remain the only means of accessing
segmented/banked memory; format operations never manufacture a flat
pointer for those devices. Hardware acceleration RG_Ops remains separate.
The existing INDEX8 fast fills and same-format raw blits now use optional
fill_row/blit_row entries. Clipping and overlap direction remain in the
shared raw renderer. Other formats use the existing scalar fallback.
Cross-format raw blit remains rejected, even when storage is identical.
Hardware close clears the format table pointer as well as storage.

## Audit and remaining stages

- rgfx: all ten raw formats already implemented; dispatch selected once now.
- rg_gdi_rop: ROP2/ROP3 currently byte-specific. Add masked rg_pixel APIs
  and retain compatibility wrappers; exhaust truth tables against an
  independent bitwise oracle before changing callers.
- rg_objects: physical colors are WORD-sized, tile elements bytes, and
  realization is palette-specific. Define full-width representation and
  explicit destination-format color conversion; preserve Win16 adapter ABI.
- rg_gdi_output and rg_gdi_text: currently reject other than INDEX1/8;
  use raw color type and full-width ROPs rather than adding format branches.
- rg_cursor: saved-under already rg_pixel; AND/XOR mask semantics and
  white/invert handling are limited to INDEX1/8. Define per-format policy.
- rg_gdi_blit: limited to INDEX1/8 conversions. Generalize explicit
  color translation separately from bitwise operations; do not conflate
  monochrome GDI masks, palette indices, RGB and alpha.
- Win16 adapters: still advertise 1/8bpp DDBs and current ET4000AX modes.
  No unsupported depths should be advertised merely because host raw
  memory access works. Planar VGA is a future distinct layout.

Later extend row operations (read/write span, fills, copies, ROP spans)
where profiling shows benefit. Indirect calls may add 386 overhead;
no native speed claim. Retain existing optimized INDEX8 paths.

## Regression and native scope

The expanded test_formats_unified.c uses 20 simultaneously live devices
(flat and callback-backed for each of ten formats) and independent packed
and little-endian byte oracle. Checks full buffers, padding and untouched
bits, access above 64 KiB, out-of-range rejection, masks, table identity,
reinitialization, device copying, and rejection of same-width different
semantic raw blits. Existing raw ROP, clipping, overlap, bank-crossing and
exact INDEX8 I/O count tests remain intact.

All native components that use RG_Device must be rebuilt. This is an
internal C layout change, not a modification to GDI-owned wire structures.
Watcom and 86Box are unavailable in the host environment. A short Enhanced
mode smoke test of desktop and Paint (one colored shape and text) is
sufficient for this stage; no duplicate Standard or VGA comparison test.

Host regression result: complete `make -f makefiles/Makefile -j4 test-all`
PASS (104 PASS markers in final run). Initial clean run found a preexisting
v0110 host fixture problem, reproduced independently on the unchanged
baseline: test_win31_unified's fake MK_FP returned a one-byte object,
which GCC correctly diagnosed as too small for the newly added pattern
bitmap header path. Give the route-only stub a real PAL_BITMAP16 object
and update stale trace profile expectations (SaveTrace off, DrawColorTrace
on, both independently overrideable). No native behavior changes or
warning suppressions. Rerun hook suite and then complete test-all PASS.
