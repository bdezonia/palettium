# v0296 — checked CR34 repeat and indexed write evidence

Read docs/v0296-owner-control-write.md. v0295 D5:D5 green 34
red 82 identifies a CR34 write of unknown value. BOOTLOG still
ends at DISPLAY.drv load. Only a verified supported exact repeat
may retain the epoch. B4:xx green yy shows requested and saved
bytes on refusal. Interpret red using docs/v0294-owner-key-misc.md.
Host 137 video, 15 native VDD and 3 packer tests passed. Native
boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0297 from results.
