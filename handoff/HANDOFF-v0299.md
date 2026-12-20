# v0299 — physical CRTC controls

Read docs/v0299-owner-crtc-controls.md. v0298 D5:D5 green 35
red 82 indicates a CR35 OUT of unknown value. BOOTLOG still ends
during display initialization. v0299 verifies exact repeats for
all saved CRTC bytes and rejects alternate-RMW owner initialization.
B5 shows CR35 requested and saved bytes. See v0294 for exit codes.
Host 146 video, 15 native VDD and 3 packer checks passed. Native
desktop and DOS handback remain pending.
On the Watcom host run

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

After PASS replace only build/vdd-raw/et4k/PALVDBG.386 in the
powered-off disposable backed-up VM's C:\WINDOWS\SYSTEM.
Keep SYSTEM.INI, stock VGA and grabber. Cold boot WIN /3 /B.
If the desktop appears, exit normally without DOS apps or grabs.
Capture both LED banks and hex display. After failure power off
before file access, extract offline or cold boot first. A DOS
prompt alone cannot establish handback. Resume v0300 from results.
