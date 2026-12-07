# v0189 — first S3 Enhanced activation succeeds, desktop hangs

Read docs/v0189-s3-enhanced-isolation.md, HANDOFF-v0188.md,
HANDOFF-v0185.md, START-NEW-CHAT.txt, VALIDATION.md.
Native v0188 Standard works generally (possible uncharacterized
mouse issue), clean shutdown. Enhanced black screen/blinking
cursor, intermittent reported EMM386 complaint (code uncertain).
Enhanced log completes Enable0=1, VDD selector 003Bh, mode 69h
verified, palette/PDEVICE published. No later trace because
S3 disabled runtime DDI tracing. Actual OEM pair from S3SYSTEM.INI
matches gate: VDDS3764.386 / S3911GRB.3GR, 286 VGACOLOR.2GR.
Logs and OEM INI recorded. v0189 shares ET4000 runtime diagnostic
profile reader, preserving defaults. No hardware/engine/hook
change. Test Enhanced using exact OEM settings as a control,
RenderTrace=1 then if hang mailbox386=0 only; see docs.
