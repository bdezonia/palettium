# v0301 — one real-DOS run

Apply the incremental overlay over v0300. The last Windows run
already produced the needed sequence. Use the same backed-up,
disposable 86Box ET4000AX 1 MiB VM, powered off for installation.

1. On the Open Watcom host, from the project root, run
   `sh dos/build-vctx.sh`. Copy the fresh `build/dos/PALVCTX.EXE`
   to the guest.
2. Cold boot to plain DOS, mode 03, page 0, 80×25. Use a writable
   directory for the report. Run `PALVCTX RESET ET4K 1024`.
3. Send `PALVCTX.TXT` for either PASS or FAIL. Power off before
   extracting the file offline. Keep the installed PALVDBG.386,
   stock VGA display driver, grabber and SYSTEM.INI for this test.

The v0300 native capture has a blocked reset (SR00=01) followed by
an unsupported CR3F=00 write. Red 42h records the driver's shutdown
result. BOOTLOG ends in display initialization. See
docs/v0301-reset-qualification.md and handoff/evidence/v0300-071001-serial.log.
Use the DOS measurements to implement the v0302 release-time validation
for the relevant state, or to reject unsupported transitions precisely.
Reliable DOS handback and a system-only VGA desktop remain open.
