# v0307 — test the text attributes and font window

Apply the incremental overlay over v0306. Build on the Open Watcom host.

    sha256sum -c checksums/CHECKSUMS-v0307.sha256
    sh dos/build-vctx.sh
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

Power off the backed-up disposable VM. Install `build/dos/PALVCTX.EXE` in
the DOS test directory and `build/vdd-raw/et4k/PALVDBG.386` over
`C:\WINDOWS\SYSTEM\PALVDBG.386`. Keep the existing stock VGA display and
grabber, mouse driver, SYSTEM.INI and emulator settings.

1. Cold boot to mode 03 page zero in plain DOS and run
   `PALVCTX RETURN ET4K 1024` in a writable directory. This version adds
   the attribute, KEY and font-memory tests. If the result is nonzero,
   stop and return PALVCTX.TXT.
2. On result=0, cold boot and run `WIN /3 /B`. Exit Program Manager and
   capture the status bar as soon as DOS appears.
3. Run `VER` once. Leave the mouse still for about one minute. If DOS
   remains up, move the mouse and note whether a crash follows, and how
   soon. A crash while idle is equally informative. One successful exit
   is a first observation; repeated clean runs are needed for reliability.
4. After a failure, power off before accessing guest files offline. Return
   PALVCTX.TXT, the status screenshot, host pal.log after closing 86Box,
   and BOOTLOG if available.
