# Palettium — v0159 batched DDI unification

Read docs/v0159-ddi-unification.md, HANDOFF-v0155.md,
HANDOFF-v0154.md and HANDOFF-v0149.md. User requested batching
code iterations between native tests. v0155 through v0159 are
one cumulative patch applicable over v0154 or v0155; no intermediate
native tests required. v0159 is now native-validated; v0154 is a prior fallback.

Native and staged now share target binding/alias normalization,
resolved BitBlt and Output geometry, object realization/resolution,
header-only format admission, ColorInfo and text-color policy,
8x8 brush capture, and DIB table color interpretation. FAR pointer
checking, Win16 exports, cursor interrupt/exclusion, hardware
lifecycle and native fast callbacks remain boundary-specific.
No native mode/capability advertisement or driver filename change.
See docs for remaining live activation work.

Native test: usual complete Watcom build. Install PET4K31.DRV
from DOS, retaining v0154 fallback and existing SYSTEM.INI.
Enhanced only. Exercise drawing (filled/outlined shapes, scanlines,
polylines), Paintbrush select/drag/place, clipboard, spray, text,
mono/color patterns, BMP load/save, cursor and shutdown. Send
PALLOG.TXT with v0159 marker. The v0159 supplied map passed.
User prefers no routine map uploads: rely on mandatory build audits;
request a map only for a concrete diagnostic reason.

Next: the cumulative native refactor passed; integrate live
planar mode-12 activation as a separate step. Preserve single
renderer, fixed16 vs dynamic palette policies and native fast paths.

Final host verification: clean test-all passed (198 PASS lines);
planar target and native wrapper passed ASan/UBSan. Evidence in
handoff/evidence/v0159-*.log. Actual Watcom and VM tests subsequently passed; see native observation.
