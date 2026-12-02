# v0118 — Explicit translated bitmap transfers

## Design

`rg_color_blit` in `common/rg_color_blit.c` binds two explicit color models to a source-translation callback. It validates the model formats and masks against the initialized surfaces. `rg_gdi_blit_translated` accepts that callback and optional context in the portable raster bridge, with a destination-format solid pattern or a destination-format 8x8 brush tile. The former tile loop is now shared by translated solid, translated tile and legacy tile operations. The source is translated before the destination-width ROP3 is evaluated. Source-independent ROPs do not require a source or color models, and solid source-independent ROPs retain the fill fast paths.

Raw same-format and legacy Win16 monochrome/INDEX8 paths retain their APIs and behavior. Explicit translation also applies between surfaces with identical raw formats (different palettes, or canonicalization of padding/alpha). This is opt-in; no implicit translation occurs in raw blits. The native build still does not link the color-model wrapper or advertise additional formats. The common tile traversal changes, so native regression is appropriate.

To avoid writing partial results on an invalid palette index or failed conversion, translated source-dependent operations preflight the complete jointly clipped source extent before drawing. Translation callbacks must be deterministic and side-effect-free, with stable contexts, memory and palette state throughout the operation; the caller handles synchronization and cursor exclusion. This deliberately incurs two conversions per source pixel until optimized. Same-device overlapping transfers use existing direction-aware traversal. Distinct device objects aliasing the same storage are not supported. No allocation or temporary full bitmap is required. Existing unconverted transfers do not pay for the preflight. Alpha is interpreted according to the model, not blended. Pattern pixels must already be in destination representation.

## Validation

User host v0117: 1,052,526 scalar conversions passed. v0118 `make -f makefiles/Makefile.colorblit test`: 51,200 actual translated solid/tiled transfers (all 100 format pairs x 256 ROP3 x 2 pattern types), independent color/bit truth-table reference, source and destination clipping, entire backing-buffer comparisons including packed neighbors and padding, separate palettes, horizontal and vertical overlap at callback offsets beyond 64KiB, model mismatch, late invalid source index rejection before writes, and source-independent operations without models. AddressSanitizer/UndefinedBehaviorSanitizer passed. Clean full host suite passed (113 PASS messages). Native Watcom build/runtime pending.

## Packaging

ZIP member timestamps are timezone-naive. To avoid future mtimes when extracted in a different timezone, this incremental archive's timestamps are deliberately backdated one day from UTC. Prefer `unzip -o -DD` to use extraction-time local mtimes and prevent stale incremental builds. SHA-256 checks content, not timestamps. Old extracted files may still have future timestamps until corrected or the local clock catches up.

Next: final pixel-format dependency audit; bridge OS palette/bitmap policies where appropriate, preserve native 1/8bpp compatibility, then address the deferred Paint spray-can defect and flood-fill/cursor performance.
