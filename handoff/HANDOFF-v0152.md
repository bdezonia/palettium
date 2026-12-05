# Palettium — v0152 Watcom compatibility correction

v0151 native compile stopped at pal_ddi_bind.c:43 with E1016
("Expecting"). The line used ?: to choose an entire RG_VramOps
structure. Replace it with ordinary if/else struct assignments.
Both branches select exactly the previous callbacks; no other
rendering or binding change. Build marker v0152.

Read HANDOFF-v0151.md and docs/v0151-target-binding.md for the
architecture and native v0150 validation. v0151 did not produce a
new native driver; v0150 remains the tested native fallback.
Build normally, install PET4K31.DRV with existing SYSTEM.INI,
and send v0152 PALLOG.TXT and PET4K31.map after Enhanced smoke.
The actual Watcom compile remains to be verified.

Clean host test-all: 189 PASS messages, including both native
small/huge callback selections. Native Watcom retest pending.
