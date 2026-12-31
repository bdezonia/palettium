# v0344 Private guest V86 context checks

Apply over v0343. On the Watcom host run

    cd ~/dev/palettium
    python3 tests/test_vdd_link_graph.py --private-only
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --private-platform
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Do not pack or install build/vdd-guest/et4k/PALGRAW.386. Keep PALVDBG.386 unchanged. No repeat PALRET run needed. Restore the pre-PALRET snapshot after retaining the report.

The v0343 native report recorded two completed accesses, DX:AX=12365A7B, write and read flags 00023246 and 00023206. ARM, WRITE, READ and FINISH all gave CB0=00004000, reentry=0, debugger=0 and ms=00007930. Equal ticks do not establish clock progression or instruction provenance.

The private provider now observes the current control block around the existing scheduler checks and shares the PALRET Test_Debug_Installed shim. The exact CB0 match is a conservative filter for this lab only. It may reject valid contexts. No bit interpretation is assumed. The system-only provider links neither guest shim. The host checks both real fault flag values on synthetic B800 access and vetoes missing observations, debugger, reentry, changed status, TF, RF and protected mode. An independent instruction_scope is still required and is unset in native builds.

Next determine whether the VMM page hook can identify synchronous guest execution and exclude interrupt shadows. If it cannot, evaluate a private text page backed by guest RAM with explicit synchronization of the VGA text planes. Do not infer authorization from the observed status or repeat the same isolated D0 test.
