# v0303 — one Enhanced-mode Windows test

Apply the incremental overlay to v0302. From the project root on the Open
Watcom host, build and pack the traced system-only VDD.

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

After pack PASS, replace C:\WINDOWS\SYSTEM\PALVDBG.386 in the powered-off,
backed-up disposable VM with build/vdd-raw/et4k/PALVDBG.386. Use the
existing SYSTEM.INI, stock VGA display driver and grabber, and the
existing ISABugger/COM2 setup. Keep the host capture from this run
(the new header is V 0303 when a dump is produced).

Cold boot and run WIN /3 /B once. If Program Manager appears, exit
Windows normally and record whether the DOS prompt accepts a command
such as VER. Capture the status bar and send the host serial log with
the outcome. If startup fails, take the screenshot before powering
off and retrieve BOOTLOG.TXT offline. Avoid guest floppy or disk
copy commands after a failed session.

The v0302 DOS qualification passed both memory cases and both latch
cases. See docs/v0303-qualified-owner-reset.md for scope and trace
fields. v0303 Windows startup and normal DOS return are pending.
