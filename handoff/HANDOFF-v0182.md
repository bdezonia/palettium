# Palettium v0182 — first original S3 Trio64 Windows 3.1 target

Read docs/v0182-s3-win31.md, docs/v0179-s3-engine.md, HANDOFF-v0179.md,
HANDOFF-v0173.md, START-NEW-CHAT.txt and VALIDATION.md.
v0179 native DOS ACCEL passed exactly: 258 fills, 91 blits, 2 fallbacks,
99 pixel-reference comparisons, stage 4, no fault, DOS mode restored.
Original Trio64 4 MiB, not Trio32. Evidence v0179-PALS3.TXT.

v0180 shared Win16 platform services, v0181 S3-specific Standard-only
session and shared GDI capability/PDEVICE, v0182 PS3T6431.DRV build
with existing donor/audits. No S3 engine in this first Windows build;
no ET4000 hardware code linked into S3 target, no renderer duplication.
No Enhanced authorization: never use ET4000 VDD on S3. Native test
with separate S3 VM and stock VGA recovery, original Trio64 4 MiB,
VRAMKiB=4096, S3TrialEnable=7641, WIN /S. Build:
sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64
Copy PS3T6431.DRV, set display.drv, send C:\PALLOG.TXT on exit/failure.
See docs for full recovery steps. No routine map. ET4000 validated
native baseline remains v0173; existing default build still PET4K31.
Host test-all 226 PASS reports and S3 host link pass; no Watcom/Windows runtime yet.
Next: validated native S3 startup, then OEM Enhanced VDD policy and
shared per-op acceleration. Preserve ET4000 planar drag backlog.
