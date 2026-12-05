# v0148 — native object realization joins the shared DDI path

## Native v0147 result

The user's 800x600x256 Enhanced smoke test succeeded; the reported
Paintbrush lasso artifact was independently tested by the user and
confirmed to be standard Windows behavior. Do not special-case it in
the driver. The actual v0147 map is 64539/65536 bytes in primary code
(997 free), 9093 bytes in secondary code and 24604 bytes in DGROUP.
Imports are KERNEL-only. Evidence is in handoff/evidence/v0147-*.

## One realization mechanism

Previously the staged generic adapter translated logical pen/brush
colors with a policy, while RealizeObject called INDEX8-specific
constructors and separately attached RGB intent. Both now call
pal_ddi_pen_realize / pal_ddi_brush_realize in pal_objects.c:

- The Win16 boundary validates the target and FAR ranges, copies the
  logical pen/brush prefix, and writes the private physical object
  only after successful realization. Size queries use the same path.
- The display policy supplies foreground and hatch background
  conversion. The existing active dynamic palette binds INDEX8;
  the staged fixed16 model binds INDEX4. No 16-color fallback or
  duplicate native RealizeObject was introduced.
- Physical constructors keep the existing 12-byte pen and 276-byte
  brush ABI, width/style fallback, hatch phases and failure behavior.
  RGB intent tagging is now performed once, after the successful
  physical brush constructor, so cached monochrome reuse still works.
- The brush constructor already validates before committing output;
  the shared realization path no longer needs an extra 276-byte
  brush copy.
- Pattern BITMAP16 capture remains boundary-specific: its FAR
  selector, range and size-query conventions are unchanged. Native
  and staged tile resolution and RGB dither were unified in v0147.

The neutral policy contract, dynamic palette binding and realization
are in the existing native-linked pal_objects module. The staged
pal_ddi_objects module still contains fixed16 policy and draw/resolution
helpers; no additional native module, color model, or chipset dependency
was introduced. Legacy rg_* logical constructors remain public primitive
APIs and reference behavior in regression tests, not a second native DDI
path. Native target dispatch, FAR bitmap storage, optimized block paths,
cursor exclusion and diagnostics remain unchanged.

## Validation

Clean host test-all, 182 PASS messages, including 2048 exact physical
object comparisons (512 pens and 1536 solid/hollow/hatched brushes) per
native wrapper configuration, RGB and logical indices, all supported
pen styles, six hatches, screen/mono targets, nonzero phase, size
queries, no-op deletions and failed-output preservation. Existing
native pattern/mono spray/Output/BitBlt and staged tests retained.
Targeted ASan/UBSan validation recorded in handoff evidence.

Watcom link/segment audit and actual Enhanced smoke test are required;
native source changed, but no Watcom or 86Box here. Primary code was
already nearly full. If the build overflows, relocate truly cold native
adapter/diagnostic code using proper far gateways; do not reintroduce
depth-specific realization or change the shared renderer memory model.

## Next

After native validation, integrate common target dispatch a small step
at a time; retain storage and cursor boundary behavior. Then use one
format-aware text/cursor/DIB pipeline before activating the real
planar Windows mode. Native mode advertisement remains unchanged.
