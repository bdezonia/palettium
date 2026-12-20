# v0292 — inactive CRTC writes

Read docs/v0292-inactive-crtc-writes.md. Actual v0291 D8:B4 green
0F red 82 identifies the inactive selector OUT and a terminal failure.
BOOTLOG(9) still ends during display init. v0292 checks actual Misc
and active selector after inactive writes, retaining the data fence.
Host checks passed. Native startup and DOS handback remain open.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0293 from results.
