# v0094 — cursor ownership hardening

## Runtime evidence

v0093, PALBOOT(20261129-011351).TXT: CURSOR TIMER ON, CURSOR SCAN BATCH OFF,
RENDER TRACE OFF. No recorded foreground/background events or native repaint
calls; no Disable or BIOS restore. The hang is not exclusive to scan batching.
The earlier verbose HangTrace run completed, but this is not proof of a race.
Timer-off mode was unusable and is not a viable workaround.

## Changes

- Use the same atomic 16-bit memory XCHG pattern as the native repaint gate
  to claim compositor ownership without spinning. An unsuccessful claimant
  never releases another invocation's ownership. Recheck the draw guard after
  claiming; keep the incoming mouse mailbox and interrupt-state convention.
- Deferred foreground recovery claims that same idle guard and transfers
  ownership to draw_depth before dropping composing. Do not attempt recovery
  when there is no new foreground epoch. The switch policy itself is unchanged.
- In shared rg_cursor_show, read pixels directly into the persistent saved-under
  slot instead of passing a near pointer to an automatic pixel variable across
  rg_get_pixel. Win16 interrupt stacks need not equal DGROUP in the medium
  data model. This avoids that pointer-lifetime/segment assumption in this
  path; other Win16 code is not certified for segmented pointers by this change.
- No waiting, artificial delays, extra file operations in IRQ paths, or new
  configuration keys. Keep CursorTimer=1. Preserve the drawing optimizations.

The Windows 3.0 DDK adaptation guide sections 2.9–2.9.2 describe drawing-busy
exclusion and timer-driven cursor updates:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/
Windows 3.1 DDK CheckCursor and MoveCursor reference:
https://dos-help.soulsphere.org/ddag31qh.hlp/CheckCursor.html
https://dos-help.soulsphere.org/ddag31qh.hlp/MoveCursor.html

## Validation and limitations

Complete clean host test-all passes, including nested callback attempts during
cursor composition, ownership handoff to foreground recovery, pending movement,
save-under integrity, scan batching, and mocked unified startup/shutdown.
Host C tests model the lock but do not execute the Watcom assembly or prove
native interrupt ordering, stack behavior, or DDK ABI. A memory XCHG is atomic
on x86; this does not establish that every driver entry point is synchronized.
No native Watcom toolchain or VM was available to validate this patch.

## Runtime test

First keep RenderTrace=0, HangTrace=0, CursorTimer=1, CursorScanBatch=0, as in
failing v0093, and reproduce the Calculator minimize/restore sequence. If it
works repeatedly, enable CursorScanBatch=1 for the same test. If still hanging,
compare Standard mode (WIN /S) using the same settings and binary. Retest DOS
switching before declaring the foreground-recovery changes validated. Avoid
more unrelated changes until we can separate Enhanced-specific behavior from
the shared driver. Paint is still outside this experiment.
