# v0114 — Full-width bitmap-pattern brushes

## Baseline

v0113 Enhanced smoke test reported good. PALBOOT(20261201-232958).TXT shows successful pattern and colored pen realization, no cursor rejections or mask mismatches, and BIOS restoration. Nonfatal text reason 0004 persists. Spray-can failure and flood-fill performance remain deferred.

## Changes

- Each owned 8x8 physical tile uses 64 exact 32-bit values. Private brush storage grows from 84 to 276 bytes; pointer-free layout and logical Win16 object ABI are preserved. This increases memory/stack usage in the current native path; future compact storage optimization is possible. No performance claim.
- `rg_brush_realize_pattern_physical` accepts already translated raw pixel values, validates every entry against the surface storage mask, and copies transactionally. The existing byte constructor remains the Win16 adapter path. Pattern lookup returns `rg_pixel`, avoiding truncation on 16-bit-int platforms.
- Shared tile geometry and all 256 tiled ROP3s support all ten matching formats. Tile depth and values must match destination storage; semantic color translation is the caller's responsibility, including equal-width different formats. Source-independent operations ignore the source. Same-device overlap traversal and clipping remain unchanged.
- Win16 monochrome tile interpretation (1=background, 0=text/foreground) is unchanged. The adapter rejects non-1/8bpp tile inputs and out-of-range values before narrowing. No new DDI bitmap depths or display modes advertised. Existing INDEX1/INDEX8 mixed-format transfers retain their prior scope; broader conversion is deferred.

## Validation

Clean complete host regression returned zero, 108 PASS messages. New `make -f makefiles/Makefile.patternformats test` runs 25,600 full-width tiled ROP3 blits and 640 patterned rectangle/scanline operations over all ten formats with flat and callback-backed memory, independent per-bit ROP oracle, five clipping/overlap scenarios, nonzero pattern phase, owned tile storage, and byte-buffer checks for padding and neighboring packed pixels. Invalid depth/value rejection and transactional realization tested. Actual Win16 wrappers pass all existing tests including monochrome pattern and huge DDB E2 transfer. Native Watcom build/runtime pending; new private size requires complete native rebuild. No new performance claims.

## Next

One Enhanced-mode Paintbrush smoke test (colored shape and text). No BMP needed if correct. Generalize shared glyph rendering next, then cursor and conversion. Do not pursue spray can yet.
