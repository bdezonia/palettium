# v0358 Incremental DOS text transfer

Apply over v0357. In the Open Watcom environment run

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters grab-read
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

No installation. Keep PALRET, PALVDBG.386 and VGA.3GR unchanged. Do not install build/vdd-guest/et4k/PALGRAW.386.

The v0357 build passed locally for the user. This overlay changes both ends of the private lab protocol. Never call it on an unverified endpoint. Keep one reader per provider lifetime and reset when the provider changes.

On pending query EDX optionally proposes the visible ticket from the same VM generation. EDI echoes only a matching acknowledged ticket. A miss falls back to the full copy. An exact current ticket hit needs only a query. Otherwise the reader issues MAP0 and MAP1 with EBX guest, ECX generation, EDX pending ticket, ESI acknowledged ticket and EDI zero. Each response is a 192-bit bitmap in the same register order as a block read, low bit first. The first map covers blocks 0 through 191. The second covers 192 through 370 with zero padding. The receiver copies the old image locally into the inactive slot, replaces marked blocks and verifies the requested role and ticket again. A refused map, read or final check cannot publish an incomplete image.

The --private-platform fixture compares complete images. VGA changes one text attribute in five exchanges. ET4000AX also changes the cursor in the last partial block and uses six. A repeated ticket uses one. Initial or missed frames still take 373. These are call counts, not native timings. No continuous polling or live Win16 PM call is enabled. Next establish matched provider identity and a bulk path for initial or dense transfers.
