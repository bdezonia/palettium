# Palettium — v0155 common resolved BitBlt

Read docs/v0155-resolved-bitblt.md, HANDOFF-v0154.md,
HANDOFF-v0151.md and HANDOFF-v0149.md. Supplied v0154 PALLOG.TXT
confirms correct Enhanced 800x600x256 runtime, zero point/cursor
failures and orderly shutdown. No v0154 map supplied; last actual
map audit v0150. Native v0154 is fallback.

Native and staged BitBlt share binder, alias normalization and now
rg_gdi_blit_resolved operation selection (solid/tile, binary raw/mask,
uniform pattern reduction, ternary). Native same-screen shortcut,
FAR checks, cursor exclusion, trace and optimized storage preserved.
No new mode advertisement or native planar activation.

Native test: usual complete Watcom build, copy new PET4K31.DRV from
DOS, existing SYSTEM.INI. Enhanced Paintbrush selection/drag/place,
clipboard, fill, spray and pattern/mono transfers, text/cursor and
normal shutdown. Send PALLOG.TXT (v0155 marker) and PET4K31.map for
runtime and current code reserve verification. No Standard repeat.

Next shared Output dispatch and drawmode/color-policy integration;
then text/cursor/DIB before native planar activation.

Clean host test-all: 194 PASS messages; targeted ASan/UBSan pass
(leak detection disabled for host environment).
