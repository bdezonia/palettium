# v0195 — correct startup shadow initialization order

Read docs/v0195-s3-startup-order.md, HANDOFF-v0194.md,
HANDOFF-v0193.md, HANDOFF-v0192.md, docs/v0190-s3-oem-contract.md,
START-NEW-CHAT.txt and VALIDATION.md.
User reports v0194 immediate post-splash crash, possible EMM386,
no PALLOG. Exact stage/exception not known. Source regression:
v0194 seeded all video banks before private service 0A registration
and GP fault hook, leaving bank 4 selected at registration. This is
a concrete violation of previously successful startup order, not
a proven cause of the crash. v0195 separates prepare (allocation only)
and activate (read/attach), preserves 0A -> five-bank smoke -> 0D
capture -> seed -> GDI publication. Seed finishes bank zero and
stale/interrupted ownership prevents attaching. New seed markers.
12 bridge scenarios and host actual-bank integration check ordering,
failed startup, interrupted seed and all replay tests. Full suite
235 PASS reports and S3 ASan/UBSan passed. Native test pending.
Same Enhanced INI/S3Accel=0, build/install, boot first then DIR/EXIT
if boot works. No Standard/map retest. Last usable v0192 direct path
retained in archive/Git history. No VESA/engine/config change.
