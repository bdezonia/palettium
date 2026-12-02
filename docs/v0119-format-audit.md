# v0119 — Shared renderer pixel-format audit

## Baseline

The user reported v0118 working in Enhanced mode. Its runtime log
(PALBOOT 20261202-001544) includes successful 8-bit pattern realization and
E2 text-mask composition, zero cursor rejections/mask mismatches, and BIOS
restoration. The existing nonfatal text reason 0004 is still present.

## Remaining shared restriction corrected

GDI monochrome transfers are mask operations, not RGBA translations:

- INDEX1 -> any other supported format: source 0 selects the physical
  destination text color, source 1 selects the physical destination background.
- Any other supported format -> INDEX1: source pixels equal to the physical
  source background map to 1, all others to 0.
- Same-format raw copies remain raw; two non-monochrome unequal formats
  require explicit color translation through `rg_color_blit`.

The destination mask is used to validate expansion colors; the source mask
validates the comparison color during reduction. Retain legacy byte argument
checks for raw INDEX1/INDEX8 and the unused text argument for INDEX8-to-mono.
`rg_gdi_blit_color`, `rg_gdi_blit_pattern`, and `rg_gdi_blit_tile` now use the
same mono source mapping and validation. The duplicate mixed-solid ROP3
loop is replaced by the existing clipped, overlap-aware tiled/translated
traversal. Binary and uniform pattern shortcuts, raw hardware blit override,
fill overrides and ordinary raw color semantics are retained. This patch
introduces no additional native DDI formats or implicit palette conversion.

## Audit of every common/*.c translation unit

| Module | Findings and disposition |
|---|---|
| rgfx.c | Packed/byte storage handlers, format-to-table selection, RGB packing, and optional INDEX8 row fast paths are legitimate format-specific operations. Raw blit deliberately requires identical semantic formats. All ten formats have generic fallback. |
| rg_gdi_rop.c | Full-width bitwise operations with caller-provided storage mask; byte convenience wrappers remain for legacy callers. |
| rg_gdi_blit.c | Shared full-width traversal; remaining explicit 1/8-only monochrome conversion removed in v0119. Explicit semantic translation separate. Same-device overlap supported; different device instances aliasing storage require caller normalization. |
| rg_gdi_output.c | Supported rectangles, scanlines, polylines use full-width physical objects, selected pixel ops and mask; no per-depth drawing restrictions. Geometry and nominal pen-style coverage are not complete GDI coverage. |
| rg_gdi_text.c | Monochrome font bytes are input encoding, not destination format; full-width destination colors and run-based fill dispatch. Glyph size and signed-coordinate limits independent of color depth. |
| rg_cursor.c | Raw AND/XOR compositor and saved-under pixels work across all ten formats. Monochrome mask encoding, not a limitation on destination depth; no alpha blending. |
| rg_objects.c | Full-width physical constructors work for all formats. Legacy logical COLORREF/palette and byte-tile constructors intentionally remain Win3.x INDEX8/INDEX1 convenience APIs. Physical tiles validate storage depth/range; caller supplies destination-translated values, not arbitrary same-depth foreign colors. |
| rg_color.c | Independent encode/decode tables and palette callbacks. 256-entry convenience table is not a limit on INDEX16 callback models. RGBA is the intermediate color representation, not the raw pixel. |
| rg_color_blit.c | Explicit model checks and translated ROP3 transfers; all 100 format pairs host-tested. Preflight costs two conversions per pixel; no implicit raw translation. |
| rg_palette.c | This is the Win3.x 256-entry system palette, with 20 static colors and logical/physical translation conventions. `rg_palette_remap_rect` is specific to INDEX8. Other formats can use color-model callbacks; do not change Windows' system palette policy into a purported universal palette. |
| rg_hardware.c | Surface initialization derives storage from the actual mode. Existing hardware palette API caps indices at 255; a future backend with a larger hardware palette needs an explicit capacity/API extension. Not a rendering restriction. |
| rg_win31_screen.c | Legacy screen binding validates stride using format-specific minimum; generic raw blit delegation. Native screen host's selected mode remains INDEX8. |

No remaining destination-depth exclusion found in the audited supported
physical geometry, glyph, cursor, raw or translated rendering operations.
This is a scoped code audit and host regression milestone, not exhaustive
proof of correctness or completion of the entire driver. There are other
limits unrelated to format, including signed coordinates, glyph dimensions,
8x8 brush tiles, unimplemented GDI functions and hardware performance.

## Native multi-depth work remains

Current working Win16 driver is still 8bpp packed ET4000AX with 1/8bpp
memory DDBs. In particular:

- `pal_gdiinfo.c`, `pal_screen_host.c`, `pal_et4k_session.c` and the ET4000AX
  backend explicitly advertise/select INDEX8. Mode setup, plane organization,
  palette/DAC and actual VRAM layout need per-card support for other modes.
- `palddi.c`/Win16 bitmap validation and binding, DRAWMODE/ColorInfo,
  RealizeObject and tile decoding still have 1/8bpp assumptions. DIB paths
  currently accept packed 1/4/8bpp BI_RGB into supported 1/8bpp DDBs. Native
  direct-color DIB and DDB negotiation is separate future work.
- `build-palddi.sh` links the portable ROP bridge but not `rg_color.c` or
  `rg_color_blit.c`. Semantic translation is available on the host, not yet
  invoked by native GDI. Native palette negotiation and DDI color interpretation
  must be integrated deliberately, retaining GDI monochrome semantics.
- Packed INDEX4 is not planar VGA. A planar backend will need a suitable
  pixel/storage mapping; the present immutable format tables describe packed
  and byte-addressable layouts only. No claim of existing planar support.
- Raw ROP semantics include RGB555/XRGB unused bits and ARGB alpha bits;
  semantic conversion canonicalizes as documented. Hardware/OS policy for
  those bits and alpha blending can be specified when new modes are enabled.

## Validation and next step

New independent byte-layout oracle: 18 directed mono/color format pairs,
256 ROP3 codes x solid/tile x two memory-access implementations = 18,432
cases, plus 576 binary transfers. Full-buffer comparisons check packed
neighbors, clipping, row padding and unchanged source. Out-of-range color
arguments and unsupported non-mono raw pairs are rejected without writes.
Sanitizers pass; clean full host suite passes (114 PASS messages).
Native Watcom compilation and Enhanced smoke test pending.

Once v0119 passes native smoke testing, close this shared-renderer
format-generalization phase for the currently implemented primitives.
Resume known compatibility backlog first: Paint spray can (white on black
fails), with `Pixel` currently routed only through the screen-host path and
memory-DDB support a concrete candidate. `ScanLR` is also screen-host only;
fix general DDI semantics rather than special-casing applications. Retain
flood-fill/cursor blinking and text/bulk performance as subsequent priorities.
Do not expand native modes until current baseline correctness is established.
