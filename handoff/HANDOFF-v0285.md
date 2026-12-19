# v0285 — graphics entry image is not a DOS text seed

Read docs/v0285-native-entry-video-state.md. Actual v0284
86Box trace 47:12, green 03, red 02 proves Sys_VM_Init boot
authorization reached a stable BDA in mode 12h. WIN.COM logo
runs before WIN386. The previous platform's hard-coded mode03
and 80x25 shape gate refused the valid splash-screen boundary.
Treat BDA slices as opaque entry data, separate from existing
strict text seed. Capture actual hardware with all prior
authorization, board, fence, VRAM verify and owner gates.
Recheck entry BDA at first arm. System-only teardown restores
the immutable VMM entry image, not claimed pre-WIN firmware
state; correct actual DOS return remains a native qualification.
Both base VGA and ET4000AX tested with text and graphics
initial states, mutation refusal, real owner page/port and
entry restore. No extra board or mode table and no guest grant.

Next run same traced real selected lab build/pack:
--board et4k --system-only-lab --trace-isabugger.
Copy fresh PALVDBG.386, same selected display line and stock
VGA display/grabber, cold boot WIN /3 /B. Keep logo. If desktop
appears, no DOS VM; exit normally and note readable prompt.
If failure, report full status bar. Trace now distinguishes
fence error/page, capture/restore step, route-arm step and
changed BDA. Native matched PM/services/driver/grabber and
DOS guest/normal exit qualification remain pending.
