# v0345 Private B800 text page transfer

Apply over v0344. From the Watcom host run

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --private-platform
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

No VM installation. Keep PALVDBG.386 unchanged and leave build/vdd-guest/et4k/PALGRAW.386 unpacked.

The proposed fast path lets the CPU execute ordinary RAM accesses. The new helpers cover the first 4096 bytes of the qualified 80x25 color text window, including its 96-byte tail. A caller must own disjoint resident RAM and a zeroed baseline, serialize writers and revoke writable aliases before commit. No native mapping is made. The transfer validates guest lifetime and layout, checks the entire baseline before mutation, writes changed bytes through the board decoder, verifies readback and emits one modification notification per changed batch. That timestamp reflects synchronization time only. Partial write or verification failure invalidates the private image.

The focused fixture changes every byte on VGA and ET4000AX and checks the complete store, captured cells, latches, unchanged commits, a conflicting final attribute, stale references and layout changes. The fixture uses ordinary host RAM. There is no claim that native reads update VGA latches or that writes can yet be timestamped at instruction time.

Next design the private mapping lease and revocation rules, including page closure on layout changes, timer capture and teardown. Do not map any physical VGA aperture or bypass the existing map checks. A mapped RAM page cannot reproduce latch-sensitive reads, so restrict its use and handle transitions before exposing a different VGA access mode.
