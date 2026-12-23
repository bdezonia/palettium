# v0339 — One private DOS guest

Apply over v0338. From the Ubuntu Watcom environment run

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --private-platform
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Expect both private platform PASS lines and build/vdd-guest/et4k/PALGRAW.386. This is a raw link only. Do not pack or install it. Preserve the tested PALVDBG.386. No PALDISP run.

The opt-in provider combines the existing system bootstrap, one resident guest record, a text seed, separate board extension storage, read-only instance validation, private guest port dispatch, windowed VM timers and the observed lifetime rules. The system retains physical display ownership and its immutable entry snapshot. ET4000AX uses distinct system, seed and guest extension objects. The timer cadence is 40 ms with the existing expedited request path. Graphics entry lacks an independent text seed and therefore refuses guests. The ordinary system-only command still targets build/vdd-raw.

The focused host fixture uses the actual platform factory and both board adapters with mocked hardware and VMM calls. It rejects one mismatched guest, reuses the handle, exercises the early resume and critical sequence, windowed presentation, Check_Update_Soon, guest port input, suspension, termination, release and system restoration. The machine test does not exercise a real DOS prompt or a native shell grab.

The raw build still denies private page instruction retirement pending proof of its V86 execution context. Full-screen guest ownership, live desktop PM alias handling, modification-time and message services and a matched grabber remain unresolved. Unsupported service calls can be terminal. The private lab must stay separate from the packable reference. Next address private page retirement and the unsupported service paths before any VM installation.
