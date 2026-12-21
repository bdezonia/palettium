# v0313 — full-screen Check_Update_Soon

Apply either overlay over v0312. On the Watcom host run

    cd ~/dev/palettium
    sha256sum -c checksums/CHECKSUMS-v0313.sha256
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

The packed candidate is `build/vdd-raw/et4k/PALVDBG.386`. Its eventual guest destination is `C:\WINDOWS\SYSTEM\PALVDBG.386`. For this milestone build and pack only. Keep the installed v0309 image as the native comparison. The previous desktop and handback workflows did not exercise this service. No guest run is requested.

## Implemented

The system-only lab binds service 000A:000D to the public C dispatcher through a resident frame-preserving entry. The selected platform verifies the current, sole system VM and exact registered lifetime. Once the runtime is live a confirmed full-screen hint performs a normal return. Unsupported calls still go through a terminal failure. The public ABI version remains 0100h. COM2 identifies newly built images as 0313.

The general C path distinguishes unknown, full-screen and windowed presentation. Successful Set_VM_Type commits the mode for that VM. A freshly allocated or reused guest has unknown presentation until identified. The system-only platform establishes full-screen presentation from its existing policy. A return requires the caller's EBX to match the current runnable VM. The general native link still requires a complete update service.

Host coverage exercises the system-only and guest cases, caller-frame preservation, mode qualification across handle reuse, and refusal for wrong VM and windowed mode. The GNU assembly/link and synthetic Watcom-layout packer checks cover the conditional return, the refusal path and call target. Native Watcom output and 86Box execution of this revision await local qualification.

## Next implementation

Add one pending early check per windowed DOS VM lifetime. Bind the five-millisecond VM timer and fourth eligible INT 16h poll to the same pending check. A repeated hint must keep the existing deadline. Exercise callback cancellation, races with mode changes, and reuse of a VM handle. Then connect the check to display-state and memory-change detection and to the matched shell display-change event and completion. Enable the native windowed return when that path can honor the request. The retail evidence is in [v0312](../docs/v0312-retail-update-soon.md).
