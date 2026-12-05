# Palettium v0162 — experimental native 640x480x16

Read docs/v0162-native-planar.md, HANDOFF-v0159.md, HANDOFF-v0149.md,
HANDOFF-v0143.md, VALIDATION.md and START-NEW-CHAT.txt. v0159 native
Enhanced 800x600x256 confirmed; log and map evidence included. User
requests fewer native tests and no routine map uploads.

v0160 common host/PDEVICE/screen bridge, v0161 native opt-in VGA
platform/backend and profile gate, v0162 actual wrapper tests and
startup diagnostics. Single rendering pipeline, only storage, mode
activation and palette policy differ. Native fixed16 activation
experimental, not yet Watcom/VM tested. Keep prior packed default.
Use docs for first mode-12 test; no DOS switching until validated.
Retain v0159 fallback; build audits mandatory, send log only unless
specific issue calls for map. After startup correctness, address
native GDI negotiation/behavior, planar performance, second chipset.

Final validation: clean test-all PASS (204 PASS reports); both planar
host and native wrappers pass ASan/UBSan. Evidence under handoff/evidence.

Native follow-up: desktop/exit passed, monochrome Paintbrush after
out-of-memory warning and very slow performance. Log/screenshot in
evidence. See HANDOFF-v0165.md for next batch.
