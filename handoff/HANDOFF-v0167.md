# Palettium v0167 — fixed-color DIB and shifted blits

Read docs/v0167-fixed-dib-shifted-blit.md, HANDOFF-v0165.md,
HANDOFF-v0162.md, HANDOFF-v0159.md, HANDOFF-v0149.md, VALIDATION.md.
v0165 native validated large color DDBs, no Paintbrush memory warning,
faster but icons/toolbar/warning bitmaps monochrome. Log shows zero
DIB calls. v0166 implements fixed-color RGBQUAD DIB table policy and
advertises RC_DI_BITMAP with RC_BITMAP64 but no RC_PALETTE; expected
RASTER=0099. Retain palette-device WORD behavior. v0167 handles
shifted source packed-byte block transfers, including overlap. Native
test pending. Both draw paths remain shared; no depth-specific renderer.
No routine map upload; 8 KiB reserve audit remains automatic.
Continue optimizing planar masks/text/primitive paths after native
color and shift feedback. Preserve stable INDEX8 and S3 roadmap.

Host validation: clean test-all 215 PASS reports; ASan/UBSan blit
and native-wrapper passed (LSan unavailable).
