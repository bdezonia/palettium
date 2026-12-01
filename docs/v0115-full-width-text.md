# v0115 — Full-width shared text rendering

## Baseline

User reports v0114 Enhanced smoke test looks good. PALBOOT(20261201-234046).TXT records 8x8 color pattern realization and E2 mask composition, no cursor rejection or mask mismatch, and BIOS restoration. Existing zero-count text failure 0004, spray-can defect, and flood-fill performance remain deferred.

## Changes

- Shared `rg_gdi_text_fill` and `rg_gdi_text_glyph` take `rg_pixel` rather than `unsigned` (which is only 16 bits on Win16). Both validate the physical color against the initialized surface's storage mask, and reject an absent pixel table before touching the font or framebuffer.
- All ten raw pixel formats can now use the same column-major monochrome glyph reader, run grouping, clipping, and opaque background fill. Packed pixel writes, callbacks, and optional optimized row operations continue through the existing surface and operation interfaces. No changes to font interpretation, COPY semantics, or fill/pixel hardware override priority.
- Win16 DDI remains INDEX1/INDEX8; native callers widen existing physical colors implicitly. No new display modes, font formats, alpha blending, or cross-format color conversion are claimed. RGB555/XRGB storage bits follow the existing raw storage mask contract, not an alpha-compositing contract.
- Public internal C function signatures changed; rebuild all native objects. Windows DDI export signatures and private objects are unchanged.

## Validation

`make -f makefiles/Makefile.win31text test` passes. Expanded independent glyph tests from 1,203 to 12,003 cases (ten formats, flat and callback memory, five override configurations, four font patterns, six glyph widths, five clipping scenarios, plus three previous extreme/dense cases). Reference pixels are written by an independent byte-layout oracle, including packed bits and little-endian multibyte storage. Compare complete buffers, including row padding and trailing storage. Check exact visible glyph-byte reads, grouped run count, and fill/pixel dispatch priority. Dense 128x128 glyph still reads 2,048 bytes and issues 128 fill calls. Twenty full-width fill/rejection tests cover high color bits, invalid colors where representable, null pixel table and missing drawing operations; failed operations do not write or fetch glyph data. Existing native-shaped Win16 text and huge bitmap tests pass.

Clean complete `make -f makefiles/Makefile clean` and `make -f makefiles/Makefile test-all` pass (110 PASS messages). Host is not a 16-bit compiler; Watcom native build and Enhanced runtime still pending. No speed claim.

## Next

One Enhanced-mode smoke test of colored text and a colored shape. No BMP unless wrong. Next generalize cursor compositing and cross-format conversion; retain spray-can investigation for subsequent compatibility phase.
