# v0197 — S3 engine mode capture and post-rearm checks

Read docs/v0197-s3-engine-capture.md, HANDOFF-v0196.md,
HANDOFF-v0195.md and docs/v0190-s3-oem-contract.md.
Native v0196 software run: four clean DOS round trips. Native v0196
S3Accel=1 then passed engine smoke, 75936 fills, seven blits,
280 fallbacks, two rearms, no engine faults; user reports dragging
a bit faster but Alt+Enter DOS returns corrupt. All CRTC reads FF
after return, SR4=04, GR4=04; counters falsely indicated replay
success. Root cause not proven; v0196 captured mode before engine
gate/pitch enable both startup and restore. v0197 captures engine
configuration in bank zero after startup smoke and before restore
callback 0D. Validate mapping after rearm, palette and replay,
fail closed on bad mapping; new MISC/CRTC/CR40/CR50 diagnostics.
All 236 host PASS reports and 15 lifecycle scenarios, sanitizers.
Native test pending, same INI S3Accel=1 RenderTrace=0; repeat
Alt+Enter/DIR/EXIT, send log. Recovery S3Accel=0. No ET4000 or map
needed. No physical speed claim; windowed DOS scrolling backlog.
After successful trial, new chat and original resource/VDD/grabber
and installation simplification discussions.
