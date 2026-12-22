# v0322 — resident private guest bindings

Apply over v0321. Run on the Linux host

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update

Expect a resident private guest binding and timing PASS for VGA and ET4000AX. The same run includes the v0321 release-retry check. Local build and test results are pending.

The selected board factories now supply guest preparation and extension-seed copying. The session fixture uses those functions with its controlled hardware and VMM endpoints. VGA binds the IBM 256 KiB guest model. The ET4000AX path checks the initialized context identity and uses its 1 MiB model and separate per-guest extension storage. Both reject rebinding an active guest. A failed initial timing setup unbinds the new model. Shared refresh uses the baseline synthetic raster at phase zero, in character-clock units. The platform still owns elapsed time and timing qualification.

The installed v0309 PALVDBG.386 remains the system-only reference. This step exercises the resident callbacks on the host. Next connect the private text guest to verified guest BIOS video data at VM_Critical_Init. Native guest admission still requires qualified lifecycle scope, routing and display delivery.
