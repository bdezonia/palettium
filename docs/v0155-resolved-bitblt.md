# v0155 — common resolved BitBlt dispatch

v0154 native runtime evidence confirms correct marker, Enhanced
800x600x256 operation, hook lifecycle, zero point/cursor failures,
balanced repaint suppression and orderly shutdown. No v0154 map
supplied; last actual map audit was v0150.

## One operation dispatch

Both the staged and native DDI adapters already use a common binder
and alias normalization. They now also call rg_gdi_blit_resolved in
the existing portable GDI bridge. The native wrapper no longer has
separate operation execution branches for source-free solid/tile,
source-dependent pattern/tile and binary/color cases.

- Native Win16 retains FAR guards/copies, drawmode and brush
  realization, diagnostics, cursor exclusion and the existing
  same-screen shortcut with host readiness gates.
- Staged and native both resolve only required operands, normalize
  source identity, and pass physical colors and optional resolved tile.
- The shared dispatcher selects the tile path only when the ROP3
  requires a pattern, otherwise retains solid fill, binary mask/raw
  transfer, uniform-pattern reduction and ternary paths. A required
  invalid tile refuses, rather than silently selecting a solid brush.
- Existing rg_gdi_blit_pattern API delegates to the same dispatcher;
  direct low-level solid/color/tile APIs remain for primitive tests
  and independent callers. No replacement raster kernels or
  depth-specific cases were added.

The screen-specific shortcut is retained because it is an existing
native entry path with independent token checks, not a depth-specific
renderer. No new native mode advertisement or 16-color activation.

## Validation

Native-shaped wrapper tests (trace/no trace) and staged INDEX4/INDEX8
ROP matrices pass. Portable GDI tests confirm hardware blit and fill
overrides still run, invalid unused tile is ignored, required invalid
tile refuses without modifying destination, and existing all-format
regressions remain. Native Watcom link/NE audit and Enhanced smoke
still required. v0154 native baseline is rollback.

Next: shared Output dispatch and remaining drawmode/color-policy
integration; then shared text/cursor/DIB paths before planar activation.

Host results: clean test-all exit 0, 194 PASS messages; targeted
ASan/UBSan passes with leak detection disabled.
