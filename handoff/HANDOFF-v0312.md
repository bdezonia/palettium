# v0312 — retail caller and provider comparison

Apply either overlay over v0311 and verify with `sha256sum -c checksums/CHECKSUMS-v0312.sha256`. See [the retail offsets and results](../docs/v0312-retail-update-soon.md).

This evidence checkpoint requires no build or install. Keep the tested v0309 PALVDBG.386. For baseline reproduction only, on the Watcom host run

    cd ~/dev/palettium
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

Packed file `build/vdd-raw/et4k/PALVDBG.386`; guest destination `C:\WINDOWS\SYSTEM\PALVDBG.386`.

Resume with generation-scoped deferred checks and matched windowed display delivery. The owner handles routine tests locally.
