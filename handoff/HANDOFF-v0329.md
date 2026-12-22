# v0329 — BIOS instance registration

The v0328 report returned 1777 and 244C throughout. This supports instance switching. It does not verify byte preservation.

In the v0328 retail WIN386.EXE, VDDVGA dispatch at 3200Ah selects table entry 32018h for Device_Init. Its offset 80A7h leads to 3A0A7h and the four calls described in HANDOFF-v0328.md. The VMM handler at 1ED80h links mutable records and returns FFFFFFFFh on success or zero on rejection.

The resident vm_high session registers all four ranges once at Device_Init. The runtime must stay resident and unmoved after registration. Partial success leaves accepted records linked and vetoes guest creation for the remaining lifetime. Existing external guest_bios providers retain responsibility for their own registrations. System-only and PALDISP configurations make no calls.

Apply over v0328. From the Watcom environment run

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab

The host check covers both boards and failure on the third item. The raw link checks native integration only. Do not install PALVRAW.386. Preserve PALVDBG.386.

Next model the current guest and switched page at critical initialization, retaining the private-page path. Registration alone cannot authorize a write. Require current guest identity, stable low and high mappings and initialized instance ownership. Only the two existing video slices may be seeded. Preserve the equipment word and video save pointer.
