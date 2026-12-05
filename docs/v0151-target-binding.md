# v0151 — shared live DDI target binding

## Validated native baseline

The supplied v0150 PALLOG.TXT and PET4K31.map confirm the renamed
driver, Enhanced 800x600x256 operation, normal hook lifecycle and
shutdown, and zero point/cursor failures. The actual large-model
map passes the 8 KiB reserve audit: physical code segments have
43581 and 32901 bytes used (21955 and 32635 free respectively).
DGROUP is 24712 bytes; map imports are KERNEL-only. This confirms
the structural capacity change rather than relying on estimates.

## Target binding architecture

Native Win16 and the staged INDEX4/INDEX8 adapter now both use
pal_ddi_bind_target in pal_ddi_bind.c. Screen admission (live host,
exact PDEVICE token and profile) precedes the shared binder.
The native wrapper still performs FAR header range checks/copy
and owns cursor exclusion and diagnostics. The shared binder
owns the format compatibility and storage selection:

- Exact screen token with no bitmap header returns the live device.
- Distinct nonzero memory target tokens require a validated header.
- INDEX8 permits 1bpp mono or 8bpp packed DDBs; INDEX4 permits
  mono or the checked 4x1 planar DDB provider.
- Packed storage uses one checked address map, optionally with
  the existing native small/huge byte and block callbacks. The
  selector-byte provider supplies the staged default and planar
  layout, not an additional renderer.
- All per-operation binding state is caller-owned; a union shares
  packed/planar storage. A failed bind does not access pixels.

The new native source list includes the common binder and existing
planar DDB provider. No mode or capability advertisement changes:
the live screen host still admits INDEX8 only. Native BitBlt alias
and operation dispatch, FAR entry conventions, cursor policy,
text and DIB rules remain separate integration work; do not
interpret the common binder as native planar activation.

## Validation

Clean host test-all exit 0, 189 PASS messages. Native-shaped
entry tests with trace on/off verify exact screen identity,
invalid profile refusal, the retained native byte/block hooks,
and the existing huge DDB/text/BitBlt/Output/Pixel/ScanLR tests.
The staged adapter exercises both profiles through the same binder
including existing ROP3 matrices, selector crossings and aliases.
Targeted sanitizers and host test logs are archived in handoff/evidence.

Native Watcom build, final NE import/residency/segment audits,
and Enhanced smoke still required for v0151. No Watcom or 86Box
in the host test environment. The v0150 native version is fallback.

## Next

Share validated alias normalization and operation-level BitBlt
dispatch, then Output, text, cursor and DIB color policy work.
Preserve native storage/block callbacks and cursor exclusion.
No duplicate depth-specific driver or premature mode advertisement.
