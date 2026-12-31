# v0362 Cooperative DOS screen capture

Apply over v0361 with the previously verified PALPM configuration. Use the existing disposable lab. No changes to SYSTEM.INI, PALRET, EMM exclusions, the display driver or the stock grabber.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-dos

Put build/vxd/PALPM.386, build/dos/PALDISP.EXE and tests/exes/PALGRAB.EXE on writable A:. Exit Windows completely. Preserve a copy of the working v0361 PALPM.386 on the host or use the existing snapshot. At real DOS run

    COPY A:\PALPM.386 C:\WINDOWS\SYSTEM\PALPM.386
    WIN /3

In a windowed MS-DOS Prompt in Windows run

    CLS
    ECHO HELLO FROM MY DOS WINDOW
    VER
    A:\PALDISP.EXE /SNAP

On PASS leave the DOS window open, switch to Program Manager and run A:\PALGRAB.EXE /DOS. Expect the echo, DOS version and snapshot banner. The DOS PASS line comes after capture and should be absent from the snapshot. Return A:\PALDISP.TXT and any visible discrepancy. If the sender stops, report the exact message instead. No /CHECK or /PM rerun. Do not install PALGRAW.386.

The user confirmed v0361 PALPM at 003B:037A, stock VDD at 003B:0372, the full sample and cached read, and 16/16 GDI bands. Addresses are observations from one boot only.

The DOS helper reads its own mode 3 page 0 at B800 twice for consistency and captures the cursor from BIOS data. INT 10h 1130h BH=6 provides the ROM 8x16 glyphs. The palette uses VGA defaults. Only the sender accesses the text aperture. No stock VDD API call is made. The test assumes the known, isolated v0361 machine and the same provisional device ID after replacement. It is not an endpoint discovery mechanism for other machines.

The V86 API accepts one ordered upload in six-byte fragments. The first fragment invalidates the last snapshot. Only the originating VM may continue it. The last fragment publishes three valid bytes, leaving padding zero. The one resident slot is available to trusted lab callers until overwritten or Windows exits. Use non-sensitive test content. This is a single snapshot, not automatic observation or a replacement VDD. ESI=3 gives the PM reader a logical stream ID and ticket. The reader then uses the full transfer protocol. The floppy report contains the DOS checksum, not the screen or glyph data. Stage 11 is protocol negotiation, 12 is stream availability, 13 is full transfer and 14 checks the ticket and checksum.

The host verified the LE package and an adapted x86-64 wrapper around the V86 and PM logic, including incomplete data, wrong sender and corruption refusal. Native V86 lookup, DOS font access, Win16 rendering and the new driver load require 86Box testing. The standard build-display-test.sh still builds the earlier PALDISP without /SNAP. Use grab-dos for this test.
