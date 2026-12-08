# v0200 — original resources candidate

Received PALRES2.TXT: all 80 resource identities match, image headers,
geometry, group children and LOGFONT decoded. Implemented original
deterministic 78-resource generator (two unknown custom STRINGS
deliberately omitted) with same existing driver interface, independently
generated artwork, new config/colors and version metadata. Only native
C change is boot marker with resource route; retain v0198 runtime
control and keep S3 Enhanced acceleration off. See
docs/v0200-original-resources.md for exact build/test instructions.
No Watcom/WRC or VM available here; native test pending.

Host validation: six original-resource unittest cases (all 78
identities and image geometry; masks/variants; OEMBIN; RES encoding,
determinism and exact payload audit; synthetic NE CLI corruption test;
VERSION block) pass. Full host test-all exit zero, 236 PASS reports,
plus both six-case Python resource suites. Evidence at
handoff/evidence/v0200-host-test-all.log. Actual WRC binding and native
UI resource semantics remain untested.
