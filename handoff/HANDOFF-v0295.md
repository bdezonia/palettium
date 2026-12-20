# v0295 — physical extension inventory reads

Read docs/v0295-owner-inventory-reads.md. v0294 C5:D5 green 34
red 82 identifies an active CR34 read. BOOTLOG still ends at
DISPLAY.drv load. v0295 verifies original indexed reads against
the seeded ET inventory and checks the selector and Misc. No new
extension writes. C6 means contradiction, C5 unknown. Interpret red
using docs/v0294-owner-key-misc.md. Host 135 video, 15 native VDD
and 3 packer tests passed. Native boot and DOS handback pending.

On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0296 from results.
