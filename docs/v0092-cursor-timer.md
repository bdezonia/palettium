# v0092: isolate the cursor timer callback

The user successfully minimized/restored Calculator and exited Windows
with v0091 HangTrace=1, RenderTrace=0. PALBOOT has 25,876 physical lines,
4,474 ordinary DDI ENTER/RETURN pairs, 57 DIB pairs, no text failures,
and a normal hook removal and BIOS restore. No native repaint occurred.
Cursor scan deferrals were zero, versus 50 in the earlier successful quiet
v0089 session; different cursor positions/activity and logging can affect
this count. The freeze remains unresolved, not proven to be a race.

The leading test hypothesis is asynchronous cursor composition or its
interaction with the task drawing paths and bank state. CheckCursor can run
in timer context and invokes recovery sync and the compositor; MoveCursor
only posts coordinates. Host models cannot establish native interrupt-stack
or scheduling safety. Do not insert arbitrary delays as a fix.

For unified PALWIN31 only, use a disposable VM and set these values in the
existing [Palettium] section (preserve activation keys):

```ini
RenderTrace=0
HangTrace=0
CursorTimer=0
```

CURSOR TIMER OFF at startup confirms the setting. The CheckCursor export
still counts invocations but returns without recovery sync or composition.
MoveCursor still publishes coordinates. Normal task-side SetCursor and
end-of-draw composition remain active, including scanline batching.
The pointer may lag or remain stationary when Windows is idle: its painted
location is not necessarily USER's logical mouse position. Use keyboard
window controls if the host passes the shortcuts, or operate slowly and
use only a disposable VM. Test Calculator minimize/restore, not DOS
switching or Paint. Save PALBOOT after shutdown/reset. Then compare a fresh
session with CursorTimer=1, keeping both trace options off; default is 1.
If the freeze disappears only with the timer path disabled, investigate
that path (including stack/ABI, not just a race). If both hang, investigate
other paths. One passing session is not definitive. Restore CursorTimer=1
for normal use; this is an isolation experiment, not a production fix.

Host clean test-all passes, including the actual cursor export test with
both settings, pending mailbox consumption by Pixel, and the unified
profile configuration mock. Native compilation and VM validation pending.
