# v0156–v0159 — batched Win16 DDI unification

User requested more development iterations between native tests.
This cumulative patch includes v0155 (resolved BitBlt) and four
subsequent host-validated checkpoints, over v0154 or v0155.
Native v0154 remains the last verified rollback. No new mode
activation, DDI advertisement, filenames, or system.ini options.

## v0156 — Output geometry

pal_ddi_output_resolved is the single Win16 POINT-list interpreter
for scanlines, rectangles and polylines. Both native and staged
adapters supply a bound RG_Device and resolved objects. The native
adapter retains FAR range validation, scan batching and an optional
pre-draw cursor-exclusion callback. All spans are preflighted before
the first cursor exclusion or pixel write; polyline bounds use long
coordinates (including an endpoint at 32767). The shared renderer
retains fill/pixel overrides and endpoint exclusion. No copying
entire lists or adding callbacks to the per-pixel path.

## v0157 — physical object resolution

Move drawmode and shared pen/brush resolution out of the staged-only
module into pal_objects. Both native and staged paths now use the
same display-color policy, mono pen/solid/hatch conversion, RGB
ordered dither and mono/color tile interpretation.

Native FAR objects are copied once as before. The internal in-place
resolver can discard the private copy on failure; the staged public
copying API stays atomic. Existing private physical object layout
and original cached RGB intent preserved. Native traces retain
unresolved cached object values. Mono tiles still require the
physical DRAWMODE DWORDs; other brush types do not read them.
Hatch BitBlt remains unsupported as before.

## v0158 — format and color contracts

One memory-format admission rule in pal_ddi_bind serves full bitmap
binding and header-only RealizeObject/ColorInfo (which must not
require allocated bits for size queries). The policy now supplies
forward/reverse color information, not a separate foreground-only
mapper. Native and staged realization and ColorInfo use that policy;
fixed16 and dynamic INDEX8 differ only in their actual palette
interpretation. Mono ColorInfo uses one literal RGB/bit contract.

The common DRAWMODE and text-color contracts validate the display
mask, honor independent mono foreground/background bits (including
all-white display-mask encoding), and retain the existing legacy
fallback for other color pairs. Native font validation, text metrics,
glyph traversal, cursor exclusion and optimized glyph renderer are
unchanged. The live policy factory still admits only INDEX8.

## v0159 — captured tiles and DIB colors

Both adapters capture an 8x8 cached bitmap brush through the same
bound RG_Device and rg_brush_capture_pattern, with an owned tile,
matching storage depth, and preserved absolute phase. Native still
validates the FAR brush header and contiguous bit range with Windows
APIs. GDI pattern headers may omit plane-size/huge fields; normalize
a private copy from actual checked stride, height and planes, never
alter GDI's bytes. No 64-pixel byte-format-specific native reader.

DIB table WORD interpretation is now shared through the color policy.
Logical-to-physical palette translation precedes mono matching;
0000/FFFF monochrome sentinels and logical-index color DDB bytes
retain their tested semantics. Fixed16 maps its logical indices
directly. The band transfer loop is already format-neutral and
retains existing FAR/huge checks, size queries, DWORD row padding,
bottom-up ordering and diagnostics. Same-depth color export uses
identity as before; other exports require the translate table.
Native planar DIB negotiation remains untested/not advertised.

The cursor compositor was already format-neutral; no parallel
cursor implementation or timer/interrupt redesign is needed.
Native live hardware/host/PDEVICE activation, palette negotiation
and real mode-12 operation remain future work; do not claim native
16-color support yet. The staged planar backend continues to use
the same binder, color policy, ROP and Output pipeline.

## Testing strategy

Targeted native-shaped and staged tests at each checkpoint. Final
clean full suite, then ASan/UBSan validation of staged and native
wrapper tests. Actual Open Watcom and 86Box still needed.
Keep the existing 48 KiB linker packing and 8 KiB reserve checks;
please supply the actual map after the batch test.

Next: test the cumulative native 256-color refactor once, then
integrate staged mode-12 lifecycle/activation into the live host.
Do not advertise planar DIB capability until actual GDI negotiation
is verified. Maintain one renderer and shared format contracts.

Final host verification: clean test-all passed (198 PASS lines);
planar target and native wrapper passed ASan/UBSan. Evidence in
handoff/evidence/v0159-*.log. Actual Watcom and VM tests pending.
