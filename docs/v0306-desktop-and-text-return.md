# v0306 — desktop reached, DOS handback under test

## Native result from v0305

On the 1 MiB ET4000AX in 86Box, Windows 3.1 Enhanced mode reached Program
Manager with the stock VGA display driver and grabber. BOOTLOG records
INITDONE=Display, successful loading of progman.exe, and INITDONE=Final USER.
After exiting, VER printed MS-DOS 6.22. The operator then observed an
unexpected reboot. [Boot log](../handoff/evidence/v0305-010728-BOOTLOG.TXT)

The status display remained D5:D5, green 3Fh, red 42h. The low red nibble
records a terminal refusal. The high nibble is the VDD's System_Exit report
that its entry-image restore and release path returned success. A responsive
prompt and this status do not establish a stable handback.
[Status screenshot](../handoff/evidence/v0305-190456-status.png)

The serial header identifies build 0305. The G record identifies a blocked
SR00 write from 03 to 01. The buffered events show a KEY enable, Misc E3h,
bank zero, followed by SR01–04 = 00/03/00/02 and Misc 67h. CR34, CR31
and SR06/07 are programmed, then SR00 releases reset. The Q line in v0305
describes the earlier startup reset. X identifies the subsequent lost owner
state at port 03D5h, index 3Fh, data zero, reason 05h (unqualified
extension). D reports a refused A000 page. The trace is exactly 4096 bytes
and ends mid-event. It establishes a VDD fault during text-mode programming.
It does not establish the cause of the later reboot.
[Serial trace](../handoff/evidence/v0305-serial.log)

## Changes

The common VGA observer selects the board's ordered reset profile when the
owner asserts reset and keeps that profile through release, even as Misc and
SEQ change. The original graphics sequence still uses its existing entry
conditions. Only the selected system-only AX configuration can choose the
new text sequence, from E3h, bank zero and the qualified unblanked planar
entry. Both profiles require the tracked AC phase, owner KEY proof, closed
aperture and live control checks. The text path verifies the live memory
mode at entry, matches all eleven data writes in order and compares the
standard pipeline and extension inventory at release. The post-release
CR3F zero repeat requires its live prior and readback in the qualified text
layout. The text proof does not qualify graphics-mode AC or KEY writes.

The DOS RETURN probe starts from BIOS mode 12h on bank zero. It exercises
the text reset and CR3F repeat, checks indexed controls and selector
restoration, AC phase, DAC continuation and the palette. Separate passes
check the full 1 MiB image and the four latches. The command finishes by
restoring BIOS mode 03 page zero. The host device model passes both legs.
Native DOS measurement is required before trying the updated Windows VDD.

In the v0306 serial header, Q describes the latest reset assertion. N lines
show up to sixteen original I/O records immediately preceding the first loss,
newest first. This places the nearby operations near the start of a truncated
host file. The full ring below is chronological as before.

Use the [native procedure](../handoff/HANDOFF-v0306.md). The current scope
is a stable exit to DOS with the stock VGA drivers. DOS VM switching and the
independent grabber remain later milestones.
