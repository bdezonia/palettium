# Palettium v0185 — S3 hardware acceleration in Windows 3.1

Read docs/v0185-s3-win31-engine.md, HANDOFF-v0182.md,
HANDOFF-v0179.md, HANDOFF-v0173.md, START-NEW-CHAT.txt and VALIDATION.md.
v0182 native Standard S3 startup/drawing/shutdown PASS from
v0182-PALLOG.TXT: 640x480x8, BIOS 69h, exact 4 MiB original
Trio64 gate, 63 accepted cursors, no rejects or mask mismatch,
zero point failures, BIOS 12h restored. Visual details not in log.
v0179 DOS engine 99/99 comparisons passed previously.

v0183–v0185 opt-in S3Accel=1 word ports, existing RG_Ops fill/blit,
reversible 8x2 startup shared GDI/software comparison across bank
boundary, fault/timeout and workload report. No duplicate renderer,
no new enhanced permission; S3Accel=0 default preserves v0182
software path. Test-all 227 PASS reports, S3 ASan/UBSan passed.
Actual Watcom and Windows word-port/engine runtime pending.
Build sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64,
copy new PS3T6431.DRV and add S3Accel=1 to existing [Palettium].
Use WIN /S in same S3 VM, test drawing/moving windows/drag, exit
and send PALLOG.TXT. No routine map. Next S3 Enhanced OEM VDD
contract, no ET4000 VDD reuse. ET4000 native v0173 remains baseline.
