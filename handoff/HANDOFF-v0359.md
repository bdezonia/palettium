# v0359 Protocol check and repeated blocks

Apply over v0358. In the Open Watcom environment run

    cd ~/dev/palettium
    make -s -f makefiles/Makefile.videoregisters grab-read
    python3 tools/build_win31_vdd_raw.py --board et4k --private-guest-lab

Keep PALRET, PALVDBG.386 and VGA.3GR unchanged. No installation. Do not install build/vdd-guest/et4k/PALGRAW.386.

The user built v0358 successfully. Call pal_grab_connect once per independently selected private endpoint lifetime. A private QUERY with ESI=2 and EBX/ECX/EDX/EDI zero verifies the reply signature, provider tag, revision, block size, frame size and map width. Rebinding clears visibility even on failure. Reads require the bound callback and cookie. This checks compatibility only. Never issue this request through a stock or unidentified VDD. Native endpoint discovery and the Win16 far call remain open.

With ECX=1 on an initial data query, ESI bit 16 in the reply requests a literal copy when a repeat map would cost more than it saves. Otherwise, for a zero baseline, MAP0 and MAP1 describe the requested frame itself. A clear bit repeats the previous 24 bytes. The first and final blocks must be literal. For a nonzero acknowledged baseline the v0358 changed-block semantics still apply. Every newly assembled frame requires final role and ticket verification.

The mostly blank fixture keeps the font and palette and fills the text after the first cell with spaces. It uses 211 calls. The mixed frame uses 373 calls. These exclude the initial negotiation. The results measure dispatch counts only. Dense transfers still warrant a bulk path. The viewer is unchanged and does not poll.
