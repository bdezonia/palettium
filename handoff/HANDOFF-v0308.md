# v0308 — one pre-mouse status screenshot

Apply the overlay over v0307. From the project root on the Watcom host run

    sha256sum -c checksums/CHECKSUMS-v0308.sha256
    make test-all
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

Install the packed build/vdd-raw/et4k/PALVDBG.386 in C:\WINDOWS\SYSTEM
with the backed-up disposable VM powered off. Keep the existing configuration.
Cold boot, run WIN /3 /B, exit using the keyboard and capture the status at
the DOS prompt before moving the mouse. Power off using host controls.
The v0307 DOS RETURN result stands. The screenshot is sufficient for this
run. Include a new host serial log only if available.
