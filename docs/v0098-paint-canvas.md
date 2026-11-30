# v0098 — Paint black-canvas isolation

No rendering or bitmap acceptance changes. The existing eight-record
BITMAP REJECT diagnostic now includes the first failed validation condition.
The same budget and existing boottrace path are retained; no IRQ or new
logging path is introduced. This is diagnostic, not a Paint fix. Native
logging can affect timing, and a depleted budget or suspended logger can
hide evidence. No rejection does not establish successful drawing.

Hex reason codes: 0001 missing header/layout; 0002 geometry/type; 0003
format/planes; 0004 selector too low; 0005 short stride; 0006 size above
65535; 0007 plane-byte mismatch; 0008 segment wrap; 0009 segment index.
These classify the current adapter's limitations, not the DDK's validity
rules. Multiple failures can coexist; only the first is reported.

Use v0097 baseline INI, with optional keys absent. Build and bind PALWIN31
as described in docs/v0097-baseline.md. Keep both mode authorization sets.
First smoke-test Calculator and Clock in both modes. Then cold-start each
mode independently, open Paint, note whether canvas is black before drawing,
and save PALBOOT.TXT after normal exit. Do not draw rectangles in this test.
If Paint permits changing image dimensions without drawing, separately try
128x128 and 320x240 at the same color depth, recording actual dimensions.
If Paint cannot change dimensions, skip that comparison. Keep each run's
log separate; note mode, canvas size and appearance. A small canvas that
works and a large one that fails, with matching rejection headers, would
support the huge bitmap hypothesis but not prove it. If logs are inconclusive,
next add targeted task-side diagnostics or a native bitmap probe rather than
speculatively enabling huge selector arithmetic.

Clean host test-all PASS, including new exact boundary and reason tests.
Open Watcom and 86Box runtime not available here. No donor files included.
Performance remains a planned workstream after application compatibility:
measure text, filled spans, memory/screen blits and cursor overhead with
quiet rendering; use shared fast paths with generic fallbacks and test both
modes. Preserve C89 and hardware/OS separation. The rectangle hang and text
failure 0004 remain separate issues.
