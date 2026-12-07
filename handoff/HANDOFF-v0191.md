# v0191 — integrated S3 Enhanced VDD startup candidate

Read docs/v0191-s3-vdd-bridge.md, docs/v0190-s3-oem-contract.md,
HANDOFF-v0190.md, HANDOFF-v0189.md, HANDOFF-v0188.md,
START-NEW-CHAT.txt and VALIDATION.md.

Cumulative patch over v0189 (also applicable over v0190).
User wants completed integrated code, not an intermediate checkpoint
requiring no user action. v0190 static OEM contract/legacy banking
is now connected to the actual Win16 S3 driver via resident VDD ABI,
lifecycle, notification hook and shared mode/palette reentry.

Exact OEM pair VDDS3764.386/S3911GRB.3GR. VDD lookup and assisted
save/restore, validated native mode, private 0Ah registration,
legacy bank smoke, 0Dh capture, then PDEVICE publication. Resident
state/callback, guarded non-clearing reentry; notification hook
preserves full register context and chains. On rollback/Disable
quiesce callback, reverse assist and remove hook before hardware
close. There is no demonstrated private unregister: no registration
retry in the same boot, no unload or DOS-switch claims. DOS and
Standard CR6A banking and acceleration unchanged. No VESA.

234 full host PASS reports; S3 ASan/UBSan and 8 bridge scenarios
pass. Source model of both register ABI and shared interrupt hook
passes. Native Watcom assembly/link and actual Enhanced runtime
are outstanding, not simulated successes. Next action is exactly
one native Enhanced trial per docs/v0191-s3-vdd-bridge.md, using
previously logging INI with OEM VDD/grabber entries. No routine map
or Standard repeat. No additional OEM artifacts needed.

## Native result (2026-12-07)
User confirms everything working; actual logs verify successful
Enhanced startup, drawing and orderly shutdown. See VALIDATION.md
and evidence/v0191-native-{PALLOG,BOOTLOG}.TXT. No callback invocation
recorded in the desktop run. Next: unchanged v0191, open full-screen
DOS prompt, DIR, EXIT, check existing desktop/application contents,
palette, cursor and drawing, then normal shutdown if safe.
Capture PALLOG; no new build or Standard test. Do not enable Enhanced
engine until software-path DOS VM ownership and restore are validated.
