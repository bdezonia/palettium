# v0340 Guarded private text access

Apply over v0339. Run on the Watcom host

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --private-platform
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Expect VGA and ET4000AX guarded B800 MOV passes. Leave build/vdd-guest/et4k/PALGRAW.386 unpacked and uninstalled. Keep PALVDBG.386 unchanged.

The host fixture supplies a simulated synchronous fault context. It writes 57h to B800:0002, reads it back through AL, and checks IP advancement, physical aperture counters and map count. It checks absent or denied proof, stale lifetime and missing page ingress. The platform restricts retirement to a runnable windowed guest on B8..BF with matching current VM, high alias, roster and binding.

The raw provider leaves instruction_scope null. Before enabling it, establish how Win386 identifies a synchronous V86 instruction fault and excludes debugger and interrupt shadows through publication. A matching frame alone cannot establish this. RF remains refused. Review unsupported services and grabber requirements before installation.
