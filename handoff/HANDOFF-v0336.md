# v0336 — Guest roster transitions

Apply over v0335. Run from the Watcom environment.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --bios-instance
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab

No installation. Preserve the tested PALVDBG.386. The raw link still selects the system-only platform. No new PALDISP run.

Switched guest sessions check the native control frame and live roster before handling each lifecycle notification. At Create_VM the VMM list must match the registry plus the named incoming VM before any allocation. A rejected creation may still receive VM_Not_Executable and Destroy_VM without an attached record. Only the named extra handle is accepted for those cleanup calls. Attached lifetimes require the exact registry through Destroy_VM. The ordinary hardware fence always requires an exact roster. The platform must still certify serialization and scope.

The focused VGA and ET4000AX model checks missing or foreign admission before allocation, no-record cleanup, teardown after critical refusal, successful read-only startup, suspend and resume, termination, release and reuse with a new generation. The assumed native enumeration boundaries have not been verified in 86Box. A mismatch at startup vetoes admission. Unexpected roster loss during teardown is terminal.

Next qualify these boundaries in a consolidated lifecycle diagnostic before selecting a guest-capable platform. Include the current VM, exact handle membership during creation, critical init, init and teardown, and a second lifetime in one report. Preserve PALDISP.TXT and avoid repeating the completed BIOS investigation.
