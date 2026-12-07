# v0193 — S3 Enhanced framebuffer preservation candidate

Read docs/v0193-s3-screen-backing.md, HANDOFF-v0192.md, HANDOFF-v0191.md,
docs/v0190-s3-oem-contract.md, START-NEW-CHAT.txt and VALIDATION.md.
v0192 native switch returns improved but corrupted screen; repaint repairs.
Screenshot stripes repeat every eight pixels, end near first 128 KiB.
All startup/first post-switch mode registers match; one 0Ah callback and
one 0Dh recapture, zero errors, normal shutdown. The likely remaining
defect is video-memory loss, not geometry. CR6A appears to alias CR35
readback, not an independent nonzero bank write.

v0193 backs the full visible 300 KiB software surface in page-locked
Win16 RAM during full VM ownership transitions. Same renderer and device,
storage callbacks redirected only while background, deferred palette,
direct banked replay at 4002 after private VDD callback. No VRAM offscreen
reservation, extra per-frame foreground traffic, new INI, or acceleration.
Fail-closed layout and allocation checks; no allocations or trace I/O
in callbacks. Host tests model first-two-bank overwrite and full restoration.

Native test pending: same Enhanced INI, S3Accel=0, rebuild PS3T6431.DRV,
DIR/EXIT, inspect image before repaint and repeat once if clean. PALLOG
SCREEN SAVES/REPLAYS equal, SCREEN ERRORS 0000. No routine MAP or
Standard regression. If clean, next Enhanced acceleration after full-screen
DOS switch confidence. ET4000 v0173 remains baseline.
