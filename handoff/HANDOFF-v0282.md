# v0282 — actual native replacement VDD laboratory image

Read docs/v0282-native-vdd-pack.md and NEXT-PHASE.md. v0281
user-provided ET4K Watcom raw link succeeds (memory ABI confirmed).
Raw code 19 file pages, BSS 0 file pages, DDB/table/message 1 page.
New packer accepts actual raw plus matching MAP, preserves VDD ID,
DDB/PM/fourteen ordinal addresses, checks real callback and service
thunks, materializes BSS, rebases all 176 internal relocations (77
wide) into a 22-page native-compatible-envelope object. Actual
input/output hashes and modeled relocation equivalence in
handoff/evidence/v0282-native-raw-pack.txt.

One restricted first boot requested with **PALVLAB.386** in
disposable single-CPU 1 MiB ET4000AX Win3.1 VM using confirmed
working standard VGA display/grabber configuration before replacing
only [386Enh] display=. Existing Palettium 512 KiB OEM gate MUST
not be bypassed. Do not install raw PALVRAW. No D000 probe or DOS
guest; normal exit only if desktop reached. Record exact observations.
Stock PM/grabber and unsupported ordinal may terminate; no desktop
or loader behavior is assumed. Next address actual first system
startup evidence, then matched PM/display integration/services and
guest switching. See docs for rollback.
