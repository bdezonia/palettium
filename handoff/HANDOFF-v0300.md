# v0300 — next Enhanced-mode boot

Apply this overlay to the v0299 source tree. If v0299 has only been
downloaded, apply it first. Skip the v0299 native run.

1. In the powered-off disposable backed-up 86Box VM, dedicate unused
   COM2 to the trace. In Settings → Ports (COM & LPT), enable COM2,
   select File and choose a new host outgoing file such as pal300.log.
   Enable append so a reset preserves the trace. Keep the ISABugger.
   See [86Box 6.0 port settings](https://86box.readthedocs.io/en/v6.0/settings/ports.html).
2. In the source root with Open Watcom on PATH, run both commands.

       python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
       python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

3. After pack PASS copy build/vdd-raw/et4k/PALVDBG.386 into the VM's
   C:\WINDOWS\SYSTEM over the old PALVDBG.386. Use the existing
   SYSTEM.INI, stock VGA display driver and grabber. Cold boot and run
   WIN /3 /B once.
4. If Program Manager appears, exit Windows normally. Record whether
   the desktop appeared, whether exit was normal and whether the DOS
   prompt was usable. Capture the status bar and send the host serial
   file. A complete dump has V 0300 and Z. Exit callbacks can follow Z.
   If startup fails, capture the screenshot and power off before
   touching guest files. Collect BOOTLOG offline or after a cold restart
   if it advances. The serial file is already on the host.

The v0298 screenshot shows D5:D5, green 35h, red 42h. The earlier
82h transcription was wrong. The first loss identifies a CR35 OUT.
Shutdown reported successful entry restore/release during the abort.
Normal handback and desktop initialization remain open. v0299 was
not run. Read docs/v0300-scanout-and-startup-trace.md for the mapping
boundary and trace fields. Use the full sequence to guide v0301.
