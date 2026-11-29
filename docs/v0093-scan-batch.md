# v0093: isolate cursor scan batching

The v0092 CursorTimer=0 experiment was inconclusive because pointer lag
made the test unusable. Restore CursorTimer=1. The Calculator hang remains
unresolved; tracing suppressing the symptom suggests timing sensitivity,
not proof of an interrupt race.

For unified PALWIN31, set in the existing [Palettium] section:

```ini
RenderTrace=0
HangTrace=0
CursorTimer=1
CursorScanBatch=0
```

The new switch defaults to 1 (v0092 behavior). Zero prevents BEGINNSCAN
from opening a deferred cursor redisplay series; BEGIN/END hints still
return normally. Ordinary per-operation cursor exclusion, immediate
redisplay, mouse IRQ publication, CheckCursor, and foreground recovery
remain active. No shared raster, text, hardware or IRQ assembly changes.

Repeat Calculator minimize/restore in a disposable VM, then compare a
fresh session with CursorScanBatch=1. Startup records CURSOR SCAN BATCH
OFF/ON; shutdown counters should be zero for batches and deferrals when
off. Rendering may be slower or flicker more with batching disabled, but
idle mouse motion still works via CheckCursor. If only the on case hangs
repeatedly, investigate scan-batch state transitions; if both hang,
continue looking at shared cursor/banking and other DDI paths. A pass
does not prove the race is fixed or establish its origin.

Clean host test-all passes. Actual Output and CheckCursor wrapper tests
verify normal hint returns, immediate restoration, mouse moves, and
saved-under values with batching off. Profile tests verify independent
settings. Native compiler/VM results pending.
