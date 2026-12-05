# Palettium — v0147 architecture consolidation

User explicitly requested elegance, not a permanent split between
16- and 256-color code. Read docs/v0147-ddi-consolidation.md.
v0147 replaces staged planar drawing/object code with generic DDI
target and policy-based object code. One target adapter exercises
INDEX4 and INDEX8. Native and staged share one mono RGB dither and
one bitmap-tile resolver. Old planar target/object filenames must
be removed (see patch notes).

Native INDEX8 wrapper still owns FAR marshalling, optimized storage,
cursor exclusion and diagnostics; generic target is host-only.
This is a consolidation checkpoint, not a completed native unification.
Native actual tile/dither source changed; Watcom native map/import
audit and Enhanced smoke test required. Existing primary headroom
only 1409 bytes (v0136), do not claim map capacity before native link.

Next v0148: migrate native object/target dispatch into same shared
mechanisms in small steps, preserving fast paths and existing ABI.
Do not resume separate planar text implementation. After migration,
one format-aware text, cursor and DIB path, then native planar
activation and VDD lifecycle. Preserve native v0136 fallback,
second chipset S3 Trio64 software baseline then acceleration,
no VESA, Paintbrush pixel lag and planar scalar I/O backlog.
See HANDOFF-v0146.md and HANDOFF-v0143.md for earlier evidence.
