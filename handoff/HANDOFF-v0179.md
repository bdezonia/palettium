# Palettium v0179 — first S3 native engine operations

Read docs/v0179-s3-engine.md, HANDOFF-v0176.md, HANDOFF-v0173.md,
START-NEW-CHAT.txt and VALIDATION.md. v0176 original Trio64 DOS
verified: ID 8811 rev 00, 4096 KiB, 640x480x256 native 69h,
pitch 640, bank isolation PASS, visual correct and text restored.
Earlier Trio32 refusal correctly identified wrong chip.

v0177 adds explicit engine init and synchronous rectangle fill,
v0178 same-screen BitBlt all 16 binary ROPs with overlap direction,
v0179 DOS S3TEST ACCEL compares against RAM software reference.
Only two RG_Ops overrides; shared renderer remains the fallback.
Bounded waits, no unsafe timeout replay, reset/restore on close.
No Windows changes or new advertised capabilities. PET4K31.DRV
remains v0173; planar drag lag accepted as backlog.

Host test-all 224 PASS reports, S3 ASan/UBSan passed. Native build
and actual engine not tested yet. User should build via
sh dos/build-s3trio.sh, copy S3TEST.EXE, run S3TEST ACCEL, Q
after picture, send PALS3.TXT (even on failure). No routine map.
Expected engine stage 4, fault 0, 99 comparisons, validation PASS.
Then shared Windows adapter and S3-specific session/VDD policy,
without duplication of renderer/DDI. No VESA.
