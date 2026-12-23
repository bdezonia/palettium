# v0341 Private guest Get_ModTime

Apply over v0340. Run on the Watcom host

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --private-platform
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Expect VGA and ET4000AX Get_ModTime passes. Do not pack or install build/vdd-guest/et4k/PALGRAW.386. Preserve PALVDBG.386.

The [Windows 3.0 DDK Virtual Device Adaptation Guide](https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/) describes VDD_Get_ModTime for idle polling. EBX selects the VM and EAX receives the system timer at last video modification. The private lab treats initial image publication and accepted video OUT and memory writes as activity, including repeated values and index writes. Reads and service queries never touch the clock. The host supplies system_ms and checks register preservation, timer wrap, port writes, B800 write/read and system VM refusal.

The raw provider still has no clock. Verify the Win3.1 asynchronous Get_Last_Updated_System_Time ordinal and calling convention before wiring a resident wrapper. Confirm retail activity semantics for index-only writes. Never infer physical desktop writes from private events. The v0340 V86 proof requirement remains open, as do message mode and grabber support.
