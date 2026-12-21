# v0308 — identify the B800 text-page refusal

The v0307 DOS RETURN report passed its independent full-memory and latch
passes, B800 text reads and A000 font test. Windows reached Program Manager.
DOS printed MS-DOS 6.22, remained at the prompt for about two minutes and
rebooted immediately on mouse movement. The status before that movement was
F8:E9, green 07h, red 42h. No new host serial log was reported.

F8 identifies page B8h (physical B8000h) and a ready owner epoch. E9h
encodes the odd/even addressing bits and B800 window. Green 07h encodes
released reset, enabled RAM and the common replace-write flags. These are
masked samples. Several register combinations produce exactly this status.
Red 42h reports the VDD's earlier terminal refusal followed by its successful
System_Exit restore/release report. The causal link to the subsequent mouse
trigger is unresolved.

## Reading v0308

For this refusal, the right display gives the first differing cached register
byte. The green LEDs are a bitmap of every difference from the measured text
tuple, with bit zero assigned to the first row below.

| Left display | Register | Qualified value |
| --- | --- | --- |
| 08 | SR04 | 02 |
| 09 | SR02 | 03 |
| 0A | SR01 | 00 |
| 0B | SR03 | 00 |
| 0C | Misc | 67 |
| 0D | SR00 | 03 |
| 0E | GC05 | 10 |
| 0F | GC06 | 0E |

01 reports CR36 and extension-inventory validity; 02 reports the KEY-disable
state and bank; 03 reports the unexpected bank and Misc. If the tuple
matches, 04 reports the page whose row projection failed, including an
already exposed page. Green 01 means unknown rows and 02 means the range
could not be recorded in coverage. Other layouts retain their existing
diagnostics. If COM2 is available, H records Misc, SR00–04, GC00–08 and the
prior exposure bitmap using cached state. The mapping and shutdown policies
are unchanged. No new DOS qualification is required.

See handoff/evidence/v0307-PALVCTX.TXT, v0307-020513-BOOTLOG.TXT and
v0307-195851-status.webp. The focused video-register suite passed. Full
regression and the Watcom build are delegated to the project owner.
