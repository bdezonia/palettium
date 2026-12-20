# v0292 — inactive CRTC writes during display initialization

The v0291 86Box ET4000AX run showed D8:B4, green 0Fh, red 82h.
The first loss was an OUT of 0Fh to 03B4h while the shadow selected
03D4h. This could be a byte or the low byte of a word. The trace
does not establish the caller, a second byte or actual IOAS at that
instant. BOOTLOG(9).TXT (779 bytes) ends at LoadSuccess = DISPLAY.drv
before INITDONE=Display. Red 02h records the original failure and
80h records a terminal failure. The exact shutdown step and the
cause of the earlier reboot remain unknown.

## Shared VGA policy

[FreeVGA Miscellaneous Output](https://uchicago-cs.github.io/pintos/specs/freevga/vga/extreg.htm)
describes IOAS selecting the mono or color CRTC ports. The two
single-adapter models opt into inactive write handling separately
from reads. This assumes no alternate decoder for the opposite pair.
Do not enable on other boards without checking their decode.

Keep the original bus OUT. An inactive selector must never update
the active shadow. For an inactive data byte or indexed word, keep
the pre-OUT fence and preserve the existing configuration state so
the normal page route can re-admit on demand. After each observed
byte verify full Misc and the active selector. A mismatch or missing
readback invalidates the epoch (D6). This cannot prove the absence
of arbitrary chipset side effects. Unqualified adapters retain D8
on the inactive selector. Active extensions, reset, scratch and
shutdown requirements remain unchanged.

Host regressions exercise both IOAS directions on both models,
byte and single word dispatch, closed mappings at OUTW, stable
coverage and latches, page readmission, selector and Misc mismatch
and disabled write capability. Native results pending.
