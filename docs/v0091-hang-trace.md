# v0091: late-session hang tracing

The v0090 runtime retry still froze when the Calculator upper-right window
control was clicked. Its quiet PALBOOT ended after the normal hook snapshot
(query count 4, BG/FG/repaint zero); the previous text failure markers were
absent. This does not identify the last drawing call. Keep the v0090 clip fix
and the accepted v0089 performance improvements.

For a diagnostic session with the unified PALWIN31.DRV only, set in the
existing [Palettium] section of SYSTEM.INI:

```ini
RenderTrace=0
HangTrace=1
```

Boot from a disposable snapshot; use WIN /B, launch Calculator and click the
same upper-right control once. Wait long enough to distinguish the slower
traced rendering from a freeze. If frozen, reset and save C:\PALBOOT.TXT
before launching Windows again. If it works, exit normally and save the log.
HANG TRACE ON confirms the new option is enabled.

HangTrace bypasses the usual DDI and ColorInfo budgets; the already traced
GDI wrappers record entry, available arguments and return. DIB gets a compact
entry/return path even when its verbose budget is exhausted. Bitmap sampling
and verbose DIB dumps remain off with RenderTrace=0. Output includes count
and style. Cursor IRQ and native repaint callback paths do not add file I/O.
The normal trace guards still suppress logging inside native repaint.

This is a diagnostic, not a hang fix or a performance build. Per-call file
I/O is costly and can alter timing. An unmatched entry can narrow the suspect
routine, but a completed entry/return sequence does not rule out cursor IRQ,
GDI/USER or other untraced code. Lost writes after reset can obscure the tail.
Set HangTrace=0 (or remove it) after collecting the log. No changes to raster,
cursor or switch logic are made.

Host: clean test-all passes, including actual BitBlt and DIB wrapper tests
with exhausted trace budgets and no pixel sampling; the unified profile
mock verifies the new setting defaults off and can be enabled. No native
Watcom build or VM test was performed here.
