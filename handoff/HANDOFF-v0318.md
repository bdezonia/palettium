# v0318 — test the fourth BIOS keyboard-status poll

The v0317 screenshot from the stock-VGA clone shows the complete test line and PASS for both VM timer expiry and shell acknowledgment. That client prints PASS only after the probe returns the same nonzero ticket, stage 3 and TimerFired=1. The screenshot does not display the numeric ticket. The newly uploaded text file is byte-identical to the earlier v0316 PASS report. Its ticket 1 belongs to v0316. The screenshot shows the executable launched from drive A with C:\WINDOWS as its working directory. That client opened PALDISP.TXT relative to the working directory. The boot log records VGA.DRV loading. This is sufficient evidence to proceed without repeating v0317.

The [v0317 screenshot](evidence/v0317-window.png) and [boot log](evidence/v0317-boot.txt) are preserved alongside the [earlier report](evidence/v0316-display-pass.txt).

## Build on the Ubuntu Watcom host

Apply v0318 over v0317, then run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Exit Windows in the same working DOS-window clone and install both files.

| Built file | Guest path |
|---|---|
| build/vxd/PALDISP.386 | C:\WINDOWS\SYSTEM\PALDISP.386 |
| build/dos/PALDISP.EXE | C:\PALDISP.EXE |

Reuse the existing [386Enh] display and device entries. Start WIN /3, open Main → MS-DOS Prompt in a window, then run

    C:\PALDISP.EXE C:\PAL318.TXT

Leave the window active until the verdict prints. Send C:\PAL318.TXT. The explicit path works from any DOS directory. The diagnostic automatically retries up to four times if the five-millisecond VM timer wins and its shell event completes. No boot log or v0317 rerun is needed. Keep the separate tested v0309 system-only baseline installed.

## Expected evidence and limits

A qualifying attempt has a nonzero ticket, Stage=3, Hook=1, Polls=4, PollWon=1, TimerFired=0 and a PASS verdict. A timer win is a valid race outcome, recorded separately with its observed poll count. The INT 16h hook reads the function number from the V86 client frame, counts only AH=01h and 11h in the guest with the pending request, and reflects the interrupt through the normal chain. On the fourth poll it retires and cancels the VM timer and requests boosted shell delivery. The DOS client issues four non-consuming status calls per waiting attempt. The native probe and the VDD session use the same countdown helper. The candidate does not register the hook in the system-only PALVDBG.386.

This test uses a diagnostic start request and the stock VDD's DOS window. After the two input paths are qualified, the remaining integration includes a real caller hint, ordinary polling, windowed guest ownership and a matched grabber for the Palettium VDD.
