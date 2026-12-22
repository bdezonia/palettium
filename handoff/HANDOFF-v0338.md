# v0338 — Resume before critical initialization

Apply over v0337. The stock VGA trace recorded 28 samples, three lifetimes, two completed guests, two handle reuses, five suspends and six resumes. No samples were missing and every enumerated roster matched. The reporting prompt remained open.

Both complete lifetimes followed this order. The system VM delivered Create_VM and VM_Resume. The new guest delivered VM_Critical_Init and VM_Init. The system delivered VM_Suspend and VM_Resume. The guest delivered VM_Terminate. The system delivered VM_Suspend, VM_Not_Executable and Destroy_VM. The third lifetime repeated the opening six notifications. The guest remained enumerated through destruction.

The session now acknowledges VM_Resume on an attached, unpublished creating guest. This leaves the state, BIOS, binding, physical owner and timers alone. Normal critical initialization remains mandatory. The regression replays the recorded control sequence on VGA and ET4000AX using matching synthetic BIOS data. It completes the third teardown synthetically to check cleanup. A separate case sends the early resume before a BIOS mismatch and verifies veto and release. The existing post-termination suspend path needed no change.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --bios-instance
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab

No installation or PALDISP rerun. Keep PALVDBG.386. The native selected platform remains system-only. Next address guest-capable platform composition and its startup and lifecycle scope callbacks. Preserve the native read-only BIOS policy and separate the guest experiment from the installed reference.
