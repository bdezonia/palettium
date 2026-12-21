# v0311 — Check_Update_Soon caller contract

Apply either v0311 overlay over the attached v0310 tree. Verify with
`sha256sum -c checksums/CHECKSUMS-v0311.sha256`.

Read [the caller and update findings](../docs/v0311-check-update-soon.md).
Keep the installed v0309 PALVDBG.386 as the native reference. This documentation
checkpoint requires no build, installation or VM run. The maintainer handles
routine tests locally.

For reference, the exact native baseline recipe on the Watcom host is

    cd ~/dev/palettium
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

The packed file is `build/vdd-raw/et4k/PALVDBG.386`. Its guest destination
is `C:\WINDOWS\SYSTEM\PALVDBG.386`.

Next connect the VM-scoped deferred check to the Win3.1 windowed display
notification and completion path. Preserve the strict/lab refusal until its
replacement supports the qualified cases. Keep the existing chipset boundary.
