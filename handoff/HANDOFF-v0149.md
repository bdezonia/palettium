# Palettium — v0149 scalable Win16 code model

Read docs/v0149-win16-scalable-code.md and HANDOFF-v0148.md first.
User explicitly asked to resolve code-segment growth proactively.
v0147 native map had 997 primary bytes left. v0149 changes the native
Win16 display build to Watcom -ml (large code, same far data), all
C objects rebuilt with one ABI. WLINK PACKCODE=48k, FARCALLS,
fixed/preload code and data; actual map and NE binary enforce 8192
bytes free in every physical code segment. Old manual compact-model
diagnostic/init placement and pure far gateways removed, obsolete
pal_segments.h removed. No shared renderer, chipset, DDI ABI or
drawing algorithm change beyond the included v0148 native realization
consolidation. Clean host test-all: 184 PASS messages. Host tests
cannot validate Watcom's segmented code.

Native v0147 remains the confirmed fallback. v0148 was host-tested,
no native map/runtime yet. Use v0149 directly (patch incorporates
v0148 if it has not been installed). Verify actual native link/map,
imports and Enhanced smoke before resuming native target migration.
Record real segment sizes and possible far-call performance impact.
Do not revert to a single 64 KiB primary code segment to add features.
If an individual module grows, split by responsibility, not by
color depth. Historical compact map audit remains available.

Next: consolidate native target dispatch; shared text/cursor/DIB
before native planar activation and VDD lifecycle. Preserve all
existing regressions, including lasso behavior confirmed standard
Windows (not a bug), performance backlog and second chipset plan.
See prior handoffs for exact scope and evidence.
