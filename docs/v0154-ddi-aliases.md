# v0154 — common DDI storage alias normalization

v0153 is native-tested: the Watcom keyword fix compiled, user reported
good testing, and the log confirms correct Enhanced 800x600x256 startup,
hook lifecycle, zero point/cursor failures and orderly shutdown.
Actual v0153 segment sizes not supplied.

## Shared memory alias policy

Previously the native BitBlt entry compared packed backing addresses
and the staged target adapter compared separate DDB headers. The
native comparison did not detect partial overlap at different offsets
or selectors. Both now call pal_ddi_alias_source in pal_ddi_bind.c
after validated target binding.

- Identical views normalize to the same RG_Device, preserving overlap
  traversal even when the headers or tokens differ.
- Compare actual physical layout, not the logical renderer stride.
  Planar DDBs use four plane rows per scan; packed DDBs use their
  validated address map. The comparison is insensitive to unused
  header fields and to per-operation address-window cache state.
- Refuse incompatible views of overlapping storage before the renderer
  accesses pixels. Small disjoint spans in a selector are allowed.
  Huge selector ranges are conservatively treated as occupied across
  their entire first-to-last range, as in the prior staged policy.
  Distinct selector aliases not represented by the DDB address fields
  cannot be detected here.
- Screen identity, native same-screen fast blit, cursor exclusion,
  pattern/mono realization, byte and block callbacks, and ROP kernels
  are unchanged. No per-pixel alias tests.

The shared binder/alias policy is one format-aware mechanism. No new
native mode or capability; actual native INDEX4 remains staged until
operation/color policy and hardware activation are integrated.

## Validation

Native-wrapper regressions test separate-header overlapping copies
on small and huge DDBs, conflicting geometry and partial spans,
a small DDB within a huge selector range, and adjacent nonoverlapping
memory. Existing staged planar and INDEX8 overlap tests retained, plus
a planar conflict with identical logical geometry and different pitch.
Native Watcom build/map and Enhanced smoke required for v0154.

Next: unify resolved BitBlt operation dispatch without weakening
native fast paths; then Output and text/cursor/DIB policy.

Host results: clean test-all exit 0 (193 PASS messages); targeted
ASan/UBSan passes with leak detection disabled.
