# v0260 — conditional capture without scratch reservation

Read docs/v0260-latch-read.md. v0259 direct page grant loses reliable
scratch bytes. Some VGA clones have CR22 read-only latch access through
GC04; not documented or proven on ET4000AX. Implemented optional
resident direct capture, full read-only VRAM snapshot and verification,
and unchanged restore from saved backing. Gate defaults OFF for all
real hardware. Host mocks cover base/ET4K owner switch after real-shaped
page grant, changed scratch, latch identity, verification failure.
PALVCTX LATCHREG qualifies readback versus independent physical oracle.

Requested single native test: outside Windows, freshly built
PALVCTX LATCHREG ET4K 1024 (actual VRAM capacity), on disposable
confirmed ET4000AX; return PALVCTX.TXT even if failure.
No installation, no repeat of unrelated qualification suites.
Do not assume a pass covers every possible state. If unsupported,
implement reservation/foreground policy as documented v0259.
Keep common C89 code, no VESA or retired private PM protocol.

Validation: make test-all exit 0, 368 PASS lines; 165 native jobs
planned, not executed. See handoff/VALIDATION.md.
