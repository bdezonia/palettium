# v0293 — physical KEY re-enable and exit detail

Read docs/v0293-owner-key-sequence.md. Native v0292 D5:BF green 03
red 82 identifies an ET KEY prefix and terminal failure. BOOTLOG(10)
ends at DISPLAY.drv load, identical to possibly stale (9). No evidence
yet of the next port. v0293 requires a checked active A0 suffix,
keeps pages closed during the pair and traces shutdown stages.
Host 132 video, 14 native adapter and 3 packer tests passed.
On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0294 from results.
