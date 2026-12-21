# v0309 — test DOS handback with the screen blanked

Apply either overlay over v0308. From the root on the Watcom host run

    sha256sum -c checksums/CHECKSUMS-v0309.sha256
    make test-all
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

After pack passes, power off the backed-up disposable VM. Install
`build/vdd-raw/et4k/PALVDBG.386` over `C:\WINDOWS\SYSTEM\PALVDBG.386`.
Keep the current SYSTEM.INI, stock display and grabber, and mouse configuration.
No DOS executable changed.

Cold boot, run WIN /3 /B and exit Program Manager using the keyboard.
Capture the card status at the DOS prompt before moving the mouse.
Red 44h is the expected clean VDD report (normal exit freeze followed by
entry restore/release). With that result run VER, move the mouse once and
check whether DOS still responds. If the card shows another terminal
refusal, the screenshot is enough; power off before retrieving guest
files. Report any reboot and whether it followed movement. A second
independent clean run will be needed to establish repeatability.
