# v0297 — CR31 owner observation

Read docs/v0297-owner-cr31.md. v0296 C5:D5 green 31 red 82
identifies an active CR31 read. BOOTLOG stops during display init.
The selected ET4000AX model checks a passive owner read and keeps
the sample until the next seed. Only verified identical writes
after a sample qualify. B1:xx green yy means requested vs observed
CR31 bytes. See docs/v0294-owner-key-misc.md for exit codes.
Host 139 video, 15 native VDD and 3 packer checks passed.
Native boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0298 from results.
