# v0196 — S3 Enhanced opt-in acceleration

Read docs/v0196-s3-enh-engine.md, HANDOFF-v0195.md,
HANDOFF-v0194.md and docs/v0190-s3-oem-contract.md.
Native v0195 Enhanced software succeeded: 5 DOS returns, 5 captures and
replays, zero errors/waits/retries, normal exit; startup delay accepted.
Evidence: evidence/v0195-native-DOS-return-PALLOG.TXT.
Enable existing S3 synchronous fills and screen-to-screen binary ROP
blits with S3Accel=1; default remains zero. A RAM-only RG_Device view
of the single existing shadow reuses the shared renderer before the
engine command; independent hardware smoke oracle. On loss of ownership,
pause engine and invalidate in-flight setup/polls; rearm at safe task
boundary before replay. No OEM VDD assembly or mode flag changes.
Full host suite 236 PASS reports, 13 native C bridge cases, ASan/UBSan
pass, all 16 ROPs and interrupted commands tested. Native test pending.
Apply v0196, build S3T64, change only S3Accel=1, boot/draw/drag then
full-screen DOS round trip and draw/drag again, exit and send PALLOG.
If failure restore S3Accel=0. No routine map, Standard or ET4000 test.
After this native trial, user wishes to discuss .RES independence,
VDD/grabber dependencies and simplified installation in new chat.
