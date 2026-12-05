# Palettium — v0151 shared target binding

Read docs/v0151-target-binding.md, handoff/HANDOFF-v0150.md
and handoff/HANDOFF-v0149.md. User's v0150 log/map confirm native
Enhanced 800x600x256 smoke, PET4K31.DRV and PALLOG.TXT naming.
Actual large-code segment headroom 21955 and 32635 bytes,
DGROUP 24712, KERNEL-only imports; preserve large model and
8 KiB reserve checks. Evidence under handoff/evidence/v0150-*.

Shared pal_ddi_bind_target now used by actual Win16 entry wrapper and
staged generic target adapter. One target/profile/format selection,
caller-owned union for packed or planar memory storage. Native keeps
FAR header checks and small/huge byte/block callbacks; staged uses
selector callbacks. No native planar activation or new advertised modes.
Native alias and blit operation dispatch not yet unified. Clean host
test-all 189 PASS messages; targeted sanitizer evidence included.

Native test: usual complete Watcom build, copy new PET4K31.DRV into
the existing VM (no SYSTEM.INI change), retain v0150 fallback.
Enhanced mode only; exercise Paintbrush screen/memory and mono/color
transfers, text, cursor, large bitmap operation and orderly shutdown.
Send PALLOG.TXT (v0151 marker) and PET4K31.map. No new DOS-switch
test needed unless exercising those paths deliberately.

Next: unify alias normalization and BitBlt operation dispatch with
the staged generic adapter; then Output and shared text/cursor/DIB,
before native mode-12 activation. Avoid duplicated code by depth;
use existing portable renderer and optional fast storage callbacks.
