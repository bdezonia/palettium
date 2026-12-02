# v0117 — Explicit color models

## Baseline

v0116 native Enhanced-mode cursor smoke test passed per user. PALBOOT(20261201-235755).TXT reports 54 accepted shapes, 0 rejections and 0 mask mismatches, balanced repaint enable/disable and BIOS restoration. Spray-can defect and flood-fill/cursor-blink performance work remain deferred.

## Design

`RG_PixelOps` describes raw storage, while `RG_ColorModel` describes how a physical value maps to RGBA. Each model selects encode/decode functions once. An operation may use two distinct color models even if the corresponding surfaces have identical raw formats. Color models are explicit arguments, not global video-mode state, and are not yet stored in RG_Surface; this avoids changing native object layout prematurely. A model borrows its context, which must remain valid for its lifetime. Callbacks must produce a fully initialized output on success; table descriptors and entry count must remain valid and stable while used. Palette entries may be updated between operations. No allocation, OS pointers, implicit GDI COLORREF tags, or logical palette translation occur here.

- RGB555 and RGB565 decode via high-bit replication and encode via the existing high-bit truncation rule. RGB555's pad bit is ignored on decode and cleared on encode.
- RGB888/XRGB8888 interpret 0xRRGGBB, ignore XRGB padding on decode and clear it on encode. ARGB8888 interprets 0xAARRGGBB; alpha is preserved only when the destination supports it. All non-alpha formats decode as opaque; no alpha blending is performed.
- Indexed 1/2/4/8/16 use explicit physical-index lookup and matching callbacks. Indexed colors are opaque. Small borrowed tables of 1..256 entries implement nearest squared RGB distance, lowest physical index on ties. Partial palettes can reject unassigned indices. INDEX16 can use a procedural or segmented callback to cover 65536 indices, without requiring a 256 KiB near buffer. The host test uses a procedural RGB565-indexed palette; that is an example, not an implicit default palette.
- `rg_color_translate(src,dst,p,&out)` always interprets and re-encodes; even identical-format models can have different palettes. It can canonicalize padding and duplicate palette entries. Raw bit-preserving copies remain a distinct operation. All public scalar APIs leave outputs unchanged on failure, and initialization is transactional.

## Scope

New `include/rg_color.h`, `common/rg_color.c`, `tests/test_color_formats.c`, `makefiles/Makefile.colorformats`. No existing production sources, native build recipe, Win16 object ABI or drawing path modified. Native linking/integration is deliberately deferred. This is a conversion foundation, not yet support for arbitrary converted BitBlt or DIB transfer. Next add explicit translation to existing shared blit traversal without duplicating raster algorithms, then bridge OS palette policy where required. Preserve legacy Win16 monochrome text/background expansion and background-match conversion separately; these are not ordinary RGB conversion. Plan validation for all source/destination format pairs, overlap/alias contracts, conversion failures and untouched padding. Raw same-format fast paths should remain available when translation is not requested. Native smoke test only when native code changes.

## Validation

`make -f makefiles/Makefile.colorformats test` passes: 1,052,526 explicit translations compared against reference arithmetic, exhaustive RGB555/RGB565 storage words (including the RGB555 pad bit), all INDEX16 indices, all 100 format pairs, separate same-depth palettes, duplicate tie policy, alpha, invalid arguments and output atomicity. AddressSanitizer and UndefinedBehaviorSanitizer pass on host. Clean project-wide `make -f makefiles/Makefile test-all` passes (112 PASS messages). Host C89 compiler is not native Watcom. No native compile/runtime claim for the new module.
