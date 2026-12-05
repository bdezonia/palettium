# Palettium — v0148 native object realization

Read docs/v0148-native-object-realization.md, HANDOFF-v0147.md and
VALIDATION.md. The user wants elegance, not parallel 16/256 drivers.
The native RealizeObject export and staged format-aware DDI now share
the same logical-to-physical pen/brush realization, palette policy
binding and RGB tagging. The native FAR palette/bitmap assumptions and
private object layout remain intact. v0147 already unified mono dither
and pattern tile resolution. The rest of native target dispatch still
needs migration; native planar mode remains unadvertised.

v0147 Enhanced 800x600x256 user test confirmed working. Lasso artifacts
confirmed by user to be standard Windows Paintbrush behavior. Do not
patch. Actual map 64539 primary bytes (997 free), secondary 9093,
DGROUP 24604, KERNEL-only imports; see v0147 evidence. Preserve
v0136 fallback while testing v0148. Host test-all clean pass (182 PASS
messages), targeted sanitizer and native-shaped exact-object tests.
Watcom native link, map, imports and Enhanced smoke pending; no claim
of remaining primary capacity. If overflow, separate cold native
adapter code using established far gateways, not a depth-specific
rendering fork.

Next: consolidate actual native target routing in small steps,
preserving optimized packed paths, FAR boundary and cursor exclusion;
then a single shared format-aware text/cursor/DIB pipeline, planar
activation and VDD lifecycle. No VESA. Maintain residual Paintbrush
pixel drag lag vs Microsoft VGA and planar scalar performance backlog.
Second chipset candidate S3 Trio64, with real acceleration after
software baseline. See earlier handoffs.
