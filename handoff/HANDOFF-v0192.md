# v0192 — S3 software Enhanced DOS-return restoration candidate

Read docs/v0192-s3-restore-capture.md, HANDOFF-v0191.md,
docs/v0191-s3-vdd-bridge.md, docs/v0190-s3-oem-contract.md,
START-NEW-CHAT.txt and VALIDATION.md.
v0191 native Enhanced desktop/drawing/shutdown confirmed.
Full-screen DOS return corrupts image (striping and partial
desktop, screenshot); normal shutdown; one private callback
reported success, zero errors. It verified geometry only.
v0192 fixes two concrete OEM contract discrepancies: canonical
bank zero on callback return, and 0Dh state recapture after
successful mode/palette rebuild. Blocks nested capture/reentry,
suspends timer during temporary register borrow, invalidates
bank cache on ownership transitions, traces raw mode mapping
and counters outside callback/IRQ. Software-only, no VESA,
Standard and DOS unchanged in behavior.
Host tests and sanitizers passed. One native test of v0192 using
unchanged INI, Enhanced, S3Accel=0 and RenderTrace=1, DOS DIR/EXIT.
If corrupt, check if ordinary repaint repairs, send log. No
routine MAP or second config. Do not enable Enhanced engine
until restore is working. Exact cause remains unproven.
