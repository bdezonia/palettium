# Palettium — v0153 Watcom keyword correction

v0152 native compiler still reported E1016, now "Expecting identifier",
at pal_ddi_bind.c:43 (fast->huge). This points to Watcom's extended
memory-model keyword huge, not the conditional operator alone.
Rename PAL_DDIPackedOps members small/huge to small_ops/huge_ops.
Retain the simple v0152 if/else assignments; no functional change.
New native-linked sources and palddi.c were checked for other bare
memory-model/extension identifiers. Host syntax regression substitutes
reserved tokens for huge/small to catch collisions in the binder and
planar DDB source; this is not a native compiler simulation.

Read HANDOFF-v0151.md for the shared binder and native v0150 baseline.
v0151 and v0152 never reached native runtime; v0150 remains fallback.
Use normal complete native build, existing SYSTEM.INI and PET4K31.DRV.
After Enhanced smoke send v0153 PALLOG.TXT and PET4K31.map.

Clean host test-all: 189 PASS messages; targeted keyword syntax
check and native-wrapper callback tests pass. Actual Watcom pending.
