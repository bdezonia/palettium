# v0194 — authoritative screen storage and safe foreground replay

## Native v0193 regression

The native log identifies v0193, ten allocated resident blocks,
successful registration and initial capture, normal startup. After
the first DOS switch: BG=FG=1, SCREEN SAVES=REPLAYS=0,
SCREEN ERRORS=1, private RESTORE CALLS=CAPTURES=ERRORS=0.
The second BG/FG pair leaves the same counts. The screen is now
unrecognizably striped across its full height and the user had to
hard-reset. Evidence is in handoff/evidence/v0193-native-DOS-return-*.
Unlike v0192, the private mode callback was not allowed to run.

The v0193 background capture could fail because the cursor was busy,
the hardware was inactive or the layout check did not match. All of
these poisoned restore_failed and deactivated the hardware; the
private callback therefore returned without restoring Windows' mode.
The log does not distinguish the initial failed check. Crucially,
there was no captured image to restore in the first place.

## Design

Do not try another VRAM capture inside 4001. Instead, allocate the same
ten page-locked blocks and seed the shadow once before VDD registration
and before publication to GDI, while the packed mode is known valid.
Keep this one authoritative packed software screen for the whole
Enhanced session. The generic storage wrapper forwards foreground
writes through the existing physical byte/block callbacks and services
reads from RAM. Background rendering updates only RAM. The palette
continues to use the existing defer flag. No duplicate rendering logic.

4001/4002 and 4005/4006 now update flags and cache invalidation only.
No port access, framebuffer transfer, allocation, cursor lock or file
trace in the multiplex hook. The private mode restore callback remains
independent of these events and cannot be disabled by a busy cursor
or a transient layout mismatch. Genuine mode-restore failure retains
the original quarantine. Reentry preserves the successful v0192
canonical bank-zero and 0Dh recapture behavior.

Replay at the first safe ordinary task-side DDI (including SetCursor
and DeviceBitmapBits). Always call sync before the runtime trace-budget
check; it is not dependent on RenderTrace or HangTrace. The S3 production
build includes the task DDI tracing wrappers. A cursor-busy or layout
mismatch merely postpones replay; do not invalidate the mode or destroy
RAM. Once the restored packed layout is confirmed, replay the actual
GDI palette and all visible bytes, then resume physical output and timer.
Epoch checks detect a new ownership transition before/partway through
replay and avoid publishing a stale foreground state. At most the
already in-flight physical transfer cannot be recalled; RAM remains
authoritative and the next foreground replay repairs the screen.

Foreground writes now have a RAM write as well as a physical write;
reads avoid VRAM. Net performance is unmeasured in Win16. No continuous
full-frame copying. No offscreen VRAM writes, non-S3 changes, additional
INI settings or Enhanced engine. The Standard and ET4000 routes do not
allocate this shadow. This is for the existing S3 software-only Enhanced
route; direct OEM/windowed-DOS drawing and acceleration remain untested.

## Host validation

Mock native bridge explicitly simulates busy cursor AND wrong layout
at 4001, no reads/port snapshot/cursor claim during notification, DOS
128 KiB overwrite, private callback independently succeeds, delayed
idle replay, repeated switches, foreground writes, background writes,
temporary borrowing, genuine mode failure, transient layout mismatch,
allocation failure, stale epoch and interruption within replay.
Integration with actual S3 bank callbacks exercises shared fill, XOR
overlapping blit and line, full visible-image compare, offscreen canary,
and no physical reads or writes during invalid layout. The shadow
replays via original callbacks; test is not native VMM execution.

## Native next test

Apply v0194 over v0193, rebuild/install PS3T6431.DRV, unchanged INI,
S3Accel=0. Delete previous PALLOG, open full-screen DOS, DIR, EXIT.
At the first task-side DDI the shadow should replay. If no repaint
appears immediately, press Alt once to prompt a normal DDI. Log should
show SHADOW READY; RESTORE CALLS >=1; RESTORE ERRORS=0; SCREEN REPLAYS>=1
and SCREEN ONLINE=1. WAIT CURSOR / WAIT LAYOUT / RETRIES distinguish
recoverable deferrals. No routine Standard test/map. Test more switches
only after first returns cleanly; hardware acceleration still gated.
