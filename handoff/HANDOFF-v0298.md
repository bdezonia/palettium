# v0298 — sequencer controls

Read docs/v0298-sequencer-controls.md. v0297 D5:C5 green 06
red 82 identifies an SR06 OUT of unknown value. BOOTLOG still
ends at DISPLAY.drv load. Only verified SR06/07 repeats can
retain mapping provenance. 86/87 report requested and prior
bytes, 50/51/52 report blocked SR00/SR01/Misc requests when
there is no retained loss. See v0294 for exit codes.
Host 143 video, 15 native VDD and 3 packer checks passed.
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
prompt alone cannot establish handback. Resume v0299 from results.
