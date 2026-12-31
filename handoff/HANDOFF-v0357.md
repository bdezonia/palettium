# v0357 Complete frame receiver

Apply over v0356. From the Open Watcom environment run

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters grab-read
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

The target includes private-page and compiles build/win31/grbread.obj for Win16. No installation. Preserve PALRET, PALVDBG.386 and VGA.3GR. Do not install build/vdd-guest/et4k/PALGRAW.386.

The user reported the v0356 build succeeded. The reader uses two caller-owned static buffers. Each exchange restores the entire input register tuple. A second query verifies the same guest, generation, ticket, frame length and pending/repaint role after all 371 blocks. Only then does the receiver switch the visible buffer. A refusal leaves the previous image available. Match the returned VM and generation before displaying a cached image. A caller must retire its reader when its VM lifetime ends.

The host adapter invokes the PM dispatch fixture on both chipsets. Coverage includes the full byte image, wrong generation, reentry, interrupted copy, nonzero padding, shell completion during transfer and recovery by repaint. The receiver uses 373 exchanges per successful frame. It is a correctness reference only. No Win16 far-call adapter, polling or real guest access is enabled. Next design a low-overhead bulk path and matched provider identification before attempting native communication. The viewer remains at the v0355 tested layout.
