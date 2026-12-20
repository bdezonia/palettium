# v0294 — Misc read within the owner KEY sequence

Read docs/v0294-owner-key-misc.md. v0293 C9:CC green 67 red 82
shows an intervening Misc read and generic shutdown failure.
The latest timestamped BOOTLOG ends at DISPLAY.drv load.
v0294 allows one exact board-qualified read without reopening
the aperture and separates outer shutdown failures. No evidence
yet of the next OUT. Host 133 video, 15 native VDD and 3 packer
tests passed. Native boot and normal DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0295 from results.
