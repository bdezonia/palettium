# v0361 Standalone PM provider

Apply over v0360. Build with Open Watcom on PATH and GNU binutils.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-provider

Test on a disposable copy of the working 86Box snapshot. Copy tests/exes/PALGRAB.EXE and build/vxd/PALPM.386 to writable A:. Leave PALRET, memory exclusions, VGA.3GR and all existing display settings unchanged.

1. Before adding the driver run A:\PALGRAB.EXE /CHECK via Program Manager. Proceed only on PASS 7E51 empty. Keep A:\PALDISP.TXT on this floppy. If occupied, stop and send the report.
2. Exit Windows. From DOS copy A:\PALPM.386 C:\WINDOWS\SYSTEM\PALPM.386 and add one line Device=PALPM.386 in the existing [386Enh] section of C:\WINDOWS\SYSTEM.INI. Make no other driver changes.
3. Restart Windows Enhanced. Run A:\PALGRAB.EXE /PM from Program Manager. Expect the PALPM.386 transfer title, bars, blinking and scrolling. Close the window and send A:\PALDISP.TXT. Running the EXE without arguments is the local control and overwrites the report.
4. If Windows cannot start, remove only Device=PALPM.386 from DOS or restore the snapshot. The preflight is consumed by /PM. For a fresh test after a failed transfer start with the pre-install snapshot.

The native v0360 report passed local carry, protocol, 8889 bytes, cache and 16/16 GDI rows. Its stock VDD lookup returned 003B:0372. Never hardcode or call that address.

PALPM is an isolated static VxD with a provisional lab ID 7E51, no hooks or I/O, and one immutable test frame. Its 32-bit code is assembled with GNU as on Linux. The existing LE emitter supplies the tables, and the builder checks the two relocations and payload. The native bridge remains Open Watcom. The fixture identifier is only for the isolated test. Preflight establishes absence of a published PM API before adding the VxD. It does not prove ownership of that ID. The test assumes only PALPM was added. The Win16 test checks for distinct stable endpoints, verifies a local control, negotiates, exercises a refused read, compares the entire frame and tests the cache. The regular VDD API is never a call target. No guest VRAM is read.

Failure stages 1-5 refer to v0360. Stages 6-10 are remote identification, refusal, transfer, byte comparison and cache. No native boot result yet. A Linux host harness adapted the provider for x86-64 by replacing PUSHAD and POPAD with NOPs and saving registers in the wrapper. This verifies the data path only. The test VxD does not replace the stock VDD. Do not install PALGRAW.386.
