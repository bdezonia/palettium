# Palettium v0176 — S3 Trio64 DOS bring-up

Read docs/v0176-s3trio-dos.md, HANDOFF-v0173.md, HANDOFF-v0170.md,
HANDOFF-v0167.md, HANDOFF-v0159.md and VALIDATION.md. Native user
v0173: thick brushes work better, selected pixels drag better but
lag remains. Agreed to accept baseline and move to S3; retain drag
performance backlog. No routine map needed.

v0174 index-only original Trio64 identification/CR36 report; v0175
native OEM 69h packed 640x480x256 candidate, checked layout, CR6A
banking, software renderer with optional aperture blocks;
v0176 DOS S3TEST INFO/DRAW and mock regressions. No Windows driver
source changes; ET4000AX PET4K31.DRV still build v0173. Original
Trio64 only initially. Separate recoverable DOS VM, send PALS3.TXT
and screenshot from DRAW if possible. No VESA, no new renderer.
Host test-all 222 PASS reports; ASan/UBSan S3 mock pass. Actual
Watcom build and DOS VM evidence pending. Next hardware fill/blit,
then shared Windows driver integration under explicit VDD policy.
