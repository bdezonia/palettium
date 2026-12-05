# Palettium v0165 — large DDBs and planar storage speed

Read docs/v0165-planar-bitmap-performance.md, HANDOFF-v0162.md,
HANDOFF-v0159.md, HANDOFF-v0149.md and VALIDATION.md. User reported
v0162 mode-12 desktop/exit successful but Paintbrush monochrome
after out-of-memory warning, very slow performance. Log and screenshot
preserved. v0163–v0165 one batch over v0162: RC_BITMAP64 restored
to fixed16; actual native wrapper huge planar DDB tests; VGA fills
and grouped block conversion; DDB grouped block access and common
packed ROP row/block kernel. Native test pending.

Do not advertise RC_DI_BITMAP for fixed16 yet; verify GDI negotiation.
Planar and packed both share renderer; hardware-specific operations
only at provider boundary. No frequent native tests/maps. Test 16
colors in Enhanced with unchanged SYSTEM.INI. No DOS switching yet.

Host validation: full test-all passed (210 PASS reports); planar,
native-wrapper and blit ASan/UBSan pass. See handoff/evidence.
