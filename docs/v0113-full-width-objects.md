# v0113 — Full-width physical objects and geometry

## Baseline

v0112 reported working in Enhanced mode. PALBOOT(20261201-231748).TXT records startup, color and patterned drawing, and clean BIOS restoration. User observed the Paintbrush spray-can tool draws nothing (white foreground, black canvas); defer investigation until format generalization is complete. No cause has been established. Flood-fill performance and cursor blinking also remain deferred.

## Changes

- Physical pen and solid/hatch brush colors now use an exact 32-bit C89 type, including on 16-bit-int targets and LP64 hosts. Private object storage remains pointer-free. Win16 size queries now return 12-byte pens and 84-byte brushes; layout checks cover exact field offsets. No OS logical object ABI changed. All native objects must be rebuilt.
- `rg_pen_realize_physical` and `rg_brush_realize_physical` accept already translated raw pixels, validate against the requested format's storage mask, and retain nominal-pen realization for all standard styles. Existing indexed logical-color wrappers delegate to those constructors. Color conversion remains a separate concern.
- Shared rectangle, scanline and segment primitives consume full-width physical colors and validate them for the destination format. ROP2 retains all storage bits; copy span acceleration and hardware overrides are preserved. No implicit cross-format color conversion.
- Byte-sized bitmap tiles remain limited to INDEX1/INDEX8. Full-width tile storage and general patterned ROP3 are the next stage. Native DDI still exposes only current 1/8bpp formats, and remains responsible for monochrome conversion and validation of original INDEX8 objects before narrowing.

## Validation

Clean `make -f makefiles/Makefile test-all` returned zero, 107 PASS messages. New independent per-bit oracle tests exercise all 10 formats, 16 ROP2s, clipping, nominal pens, solid/hatch rectangles, opaque/transparent hatch scanlines, segments, padding, and rejection of out-of-range colors before writes. Existing 21,504 rectangle cases and actual Win16 wrappers pass. Native Open Watcom and 86Box testing pending. No performance claims.

## Runtime

Enhanced mode only: short Paintbrush colored shape and text smoke test, then exit Windows. No spray test yet. Native private physical object sizes changed, so a smoke test is appropriate. Use existing complete build script. No new modes advertised.
