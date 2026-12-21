# v0306 — qualify graphics-to-text return

Apply either incremental overlay over v0305. From the project root on the
Open Watcom host run

    sha256sum -c checksums/CHECKSUMS-v0306.sha256
    sh dos/build-vctx.sh
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

After the build and pack pass, power off the backed-up disposable VM. Copy
`build/dos/PALVCTX.EXE` to the DOS test directory and overwrite
`C:\WINDOWS\SYSTEM\PALVDBG.386` with `build/vdd-raw/et4k/PALVDBG.386`.
Use the existing SYSTEM.INI, stock VGA display/grabber and COM2 settings.

1. Cold boot plain DOS in mode 03, page zero. From the writable DOS test
   directory run `PALVCTX RETURN ET4K 1024`. It seeds the display memory.
   On any failure stop here and return PALVCTX.TXT.
2. If PALVCTX reports result=0, cold boot and run `WIN /3 /B`. Exit Program
   Manager normally. Capture the status as soon as DOS appears.
3. Run `VER`. Leave DOS idle for at least a minute, then run `VER` again.
   Report prompt response, any reboot and its timing. This is a first
   stability check; repeatability still needs independent confirmation.
4. After a failure, power off before retrieving guest files offline. Return
   PALVCTX.TXT, the screenshot and host pal.log, plus BOOTLOG if available.
   Read the host serial capture after closing the emulator so buffered bytes
   have a chance to reach the file.
