# v0317 — DOS VM timer to display-event completion

## v0316 native result

The fresh report records ticket 1, stage 3 and a successful shell acknowledgment. The screenshot shows the complete test line and PASS inside an MS-DOS Prompt window in 86Box. The boot log lists VGA.DRV, SHELL.DLL and Program Manager. It does not name the ring-0 VDD or PALDISP.386. The matching versioned DOS reply and completion establish that the probe answered. The earlier zero-ticket refusal remains unexplained.

The [passing DOS report](evidence/v0316-display-pass.txt), [screenshot](evidence/v0316-window.png) and [boot log](evidence/v0316-boot.txt) are in the evidence directory. The earlier report is [v0316-display-refused.txt](evidence/v0316-display-refused.txt).

## Run one new test

From the Ubuntu tree with v0316 installed, apply v0317, then build both components.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

In the same working stock-VGA clone, exit Windows to DOS and replace both files.

| Build output | DOS destination |
|---|---|
| build/vxd/PALDISP.386 | C:\WINDOWS\SYSTEM\PALDISP.386 |
| build/dos/PALDISP.EXE | C:\PALDISP.EXE |

Reuse the working SYSTEM.INI with PALDISP as the additional device. Boot the clone, run WIN /3 and open Main → MS-DOS Prompt in a window. Type the following inside it.

    C:
    CD \
    PALDISP.EXE

Keep the DOS window active until the result prints (up to ten seconds). Send C:\PALDISP.TXT. Expected: v0317, a nonzero ticket, Stage=3, TimerFired=1 and PASS. A timeout or refusal report identifies the last observed state. A new ticket can start again from 1 after restarting Windows. Keep the installed v0309 PALVDBG.386 in the separate baseline VM.

## Scope

The new client issues one timer-backed request. VMM Set_VM_Time_Out (0001:003D) is called with EAX=5, the requesting VM in EBX, a ticket in EDX and a resident callback in ESI. The callback must match the waiting ticket and guest before queuing the v0316 display event. Teardown retires a waiting timer via Cancel_Time_Out (0001:003E). A clean shell completion is independently matched to the same ticket. The diagnostic distinguishes an unrecognized v0317 reply, a refused start, a pending VM timeout, a pending system event, and a pending shell completion. The old v0316 direct-start/status protocol remains available for the older client. Relevant service documentation is in Norton's Writing Windows Device Drivers (1992), Appendix F, Set_VM_Time_Out. The retail input path is documented in docs/v0312-retail-update-soon.md.

This diagnostic exercises the OS timer and delivery in a real DOS window while the stock VDD owns the display. Timer eligibility is measured in guest execution time. The test does not measure a five-millisecond wall-clock repaint or install an INT 16h hook. The next trigger to qualify is the fourth keyboard-status poll winning against that same timer. The selected system-only driver and its baseline need no rebuild or installation for v0317.
