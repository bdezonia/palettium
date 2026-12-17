# v0263 — short ET4000 packed bank diagnostic

Read docs/v0263-packed-bank-test.md. v0262 boundary remains intact;
no changes to production hardware, common VGA or Windows sources.
Pending single real native DOS result from confirmed 1MiB ET4000AX:
`sh dos/build-vctx.sh`, copy new PALVCTX.EXE, run
`PALVCTX PACKBANK ET4K 1024`, return PALVCTX.TXT.

This test covers all 16 packed segments, read/write selectors distinct,
all 4KiB aperture page endpoints and adjacent guards, independently
accessed through the earlier qualified sequential plane view. Exactly
15,360 graphics byte accesses, no status polling or key wait. A PASS
only qualifies the sampled ordinary packed replace mapping, not other
modes or packed latch behavior. Host tests reject intentional wrong
models; actual Native DOS/Watcom evidence remains pending. No Windows
driver changes and no routine Windows test required.

If physical evidence passes, implement packed bank mapping inside the
ET4000 hardware backend with explicit profile and mode gating. Preserve
independent selectors; do not broaden other capacities/boards without
evidence. Continue actual BIOS/extension transitions and full-VRAM DOS
foreground ownership. Keep Windows free of board-specific rules.
