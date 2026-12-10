# v0198 — callback-local S3 engine initialization

Read docs/v0198-s3-callback-engine.md, HANDOFF-v0197.md,
HANDOFF-v0196.md, HANDOFF-v0195.md and docs/v0190-s3-oem-contract.md.
Native v0197 startup/engine smoke OK, DOS return corrupt, hard reset.
MISC EF -> 04, CRTC reads FF, SR4 0E -> 04, GR4 00 -> 04.
Two rearms, two post-layout errors, no replays. Evidence log and PNG.
Further exact OEM interface evidence: private restore callback
sets retained flags=3 and writes engine scissor/mask before 0D;
VDD clears bit 1 on mode loss. Move rearm to callback before capture,
record prepared flag, enable only after verified foreground replay.
No engine init in ordinary task sync. Safe callback-local software
fallback on bad layout (not timeout), retained counters; temporary
loan without callback uses software, submitted interrupted command
requires mode callback. Host 236 PASS, 17 lifecycle cases and S3
sanitizers. Native pending, same INI S3Accel=1 RenderTrace=0.
One DOS DIR/EXIT, then Alt+Enter if clean, log. Recover S3Accel=0.
No map or ET4000 test. After trial consolidate chat and address .RES,
VDD/grabber and install simplification; no new dependency work yet.

## Final native result and change of direction

User reports v0198 still fails native accelerated DOS switching; no
additional log supplied. Stop this OEM-specific repair series per
user. Restore known-good v0195/v0196 software configuration with
S3Accel=0. Retain latest source and notes for future cleanup during
the independent VDD effort; no native success claim. See
NEXT-PHASE.md and revised START-NEW-CHAT.txt for new objectives.
