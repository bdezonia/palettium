# v0335 — Resident guest BIOS safeguards

The v0334 stock VGA run produced 1777, 244C across both guest startups, inactive A 74h twice, four matching mode-03 shapes and zero B changes from critical to init. The page 7 marker was isolated and restored. The only change in A was 0451h, the active cursor row. The timer pair and display acknowledgment passed. Identical second-range bytes cannot establish independent write ownership.

## Apply over v0334

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --bios-instance
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab

Keep the installed PALVDBG.386. No VM install and no PALDISP repeat. The raw link includes the safeguards but selects a system-only platform.

## Behavior

The native dispatcher requires the real VMM client and high-alias resolver for guest sessions and enforces verify-only mode. A custom BIOS installer or write ownership callback is rejected at native configuration time. The existing system-only platform does not create a guest session.

For switched sessions Sys_VM_Init records the current system's writable, matching low/high page-zero reference. An unavailable reference closes guest creation without failing the desktop. The creating guest must arrive through the exact VM_Critical_Init frame. The session checks scheduler and client identity, reentry, registration, registry generation, the startup frame, the active alias pair and every inactive high entry. It reuses the fence's read-only exact circular roster check before resolving the guest alias and at completion. No aperture mappings or ports are modified by these checks. The platform must independently exclude competing execution for the whole operation.

Native verification compares all 37 bytes twice with the qualified seed before publication. A different cursor can cause a veto even with an otherwise compatible text shape. No store is attempted in verify-only mode. The separately modeled repair path still requires explicit ownership, skips matching bytes and checks each changed byte. The host checks cover both boards and failure cases. Existing private-page sessions retain their private-page policy outside the selected native dispatcher.

## Next

Implement the guest-capable platform's lifecycle and roster handling, including Sys_VM_Init to Create_VM transitions, and model the current guest and inactive system together. Keep the desktop baseline separate. Resolve any seed mismatch before enabling native guest writes. Bundle native checks into one run when a new native observation is actually needed.
