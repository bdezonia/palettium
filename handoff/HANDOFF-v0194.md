# v0194 — repair v0193 switch regression and preserve authoritative pixels

Read docs/v0194-s3-shadow.md, HANDOFF-v0193.md, HANDOFF-v0192.md,
HANDOFF-v0191.md, START-NEW-CHAT.txt and VALIDATION.md.
v0193 actual native log confirms initialization/ten allocations,
but SCREEN SAVES=REPLAYS=0, SCREEN ERRORS=1 and private RESTORE CALLS=0.
Severe whole-screen vertical striping; hard reset required. Failed
background guard or layout validation poisoned private mode restoration.
Exact failed check is unknown; no pixels had been saved or replayed.
v0194 eliminates that dependency: seed resident packed RAM once
during startup, keep it authoritative during foreground and background,
write-through only while physical output is owned. No capture or port
I/O in 4001/4002; independent v0192 private callback mode/0Dh reentry.
Replay entire image + palette only at first safe task-side DDI, rather
than inside the multiplex hook. Busy/layout mismatch defers, never
poisons mode. Epoch checks catch interruption. Original renderer,
storage interfaces and Standard/ET4000 behavior unchanged. Native
foreground performance not measured, no new configuration, no VESA.
Host integration and eleven lifecycle cases validate shadow.
Native next: Enhanced S3Accel=0, unchanged INI, build, DIR/EXIT.
If clean, repeat once; otherwise send PALLOG and screenshot. No map
or routine Standard test. Keep Enhanced engine disabled until clean.
