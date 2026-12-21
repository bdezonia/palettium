# v0305 — test protected-mode display initialization

Apply the v0305 overlay to v0304 and run these commands from the project root
on the Open Watcom host.

    sha256sum -c checksums/CHECKSUMS-v0305.sha256
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

After the packer passes, power off the backed-up disposable VM. Copy
`build/vdd-raw/et4k/PALVDBG.386` over `C:\WINDOWS\SYSTEM\PALVDBG.386`.
Use the existing SYSTEM.INI, stock VGA display driver and stock grabber.
The v0304 DOS qualification is complete.

1. Cold boot and run `WIN /3 /B` once.
2. If Program Manager opens, exit Windows normally and run `VER`.
   Record both desktop entry and whether DOS responds.
3. If Windows aborts, capture the ISABugger status bar. Power off
   before retrieving BOOTLOG offline. The screenshot is sufficient to
   report a PM refusal even if the host serial log is empty.

See [the v0304 evidence and v0305 status decoder](../docs/v0305-display-address-notification.md).
