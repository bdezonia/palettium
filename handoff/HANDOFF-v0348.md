# v0348 Mapped display updates and two-stage teardown

Apply over v0347. In the Watcom environment run

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters private-page
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Expect seven host PASS lines and build/vdd-guest/et4k/PALGRAW.386. Do not pack or install it. Keep PALVDBG.386 and the current PALRET snapshot unchanged. No repeat PALRET test.

Native v0347 on Windows 3.1 reported two verified D0 cycles, prior contents retained, four total faults, state 9 and detach 3. This supports retry on mapped RAM and the sequence of NUL replacement, access closure and release. It does not qualify actual video pages or shell rendering.

B800 teardown now removes the VMM reference at VM_Not_Executable and frees the retained allocation at Destroy_VM. A missing detach cannot authorize release of a linked allocation. A false NUL replacement that leaves the same frame is terminal. Mapped capture skips the redundant reads of planes 0 and 1, freezes only the visible 4000 bytes and still captures fonts, palette and cursor. The focused fixture exercises expedited polling, ordinary timeout, queued display, simulated shell completion, late acknowledgement, invisible page tail, suspend/resume and shutdown.

Next inspect the actual grabber handoff for a frozen frame. Shell acknowledgement in a host fixture cannot prove that a DOS window renders. Boot-time and mode-transition coverage, latch-dependent access, modification timestamps and unsupported services remain open. Do not install the raw guest image or probe B800 alongside the stock VDD.
