# v0241 — native master baseline 133/134; one historical source fix

The actual user's Open Watcom run, stored verbatim as
evidence/v0240-native-NATIVE.LOG, confirms 133 of 134 jobs pass.
Both donor-free driver targets, all other linked diagnostic/probe
jobs and all 99 compile-only jobs pass; v0239 shared seed/VDD code
now native compiler-verified, NOT native VDD link/runtime verified.

Only old Win16 PALPROBE.DLL failed, due to stray literal Markdown
fence at end of windows/win31/palprobe.c (not PALPROBE.386).
Remove fence and add host regression compiling/calling the real
source with existing Win16 shims. The only reported warning,
rgfx.c W124 in flat mode, is addressed using equivalent unsigned
capacity conversion round-trip preserving narrower-object refusal.
Actual post-fix Watcom verification pending.

Rerun make native-all (or old failed target alone:
sh windows/win31/build-win16.sh). No new Windows configuration,
native runtime test, or probe installation. Next: first authoritative
system video image, initial guest policy, then ownership/bootstrap
mapping transaction. See docs/v0239-initial-image-seeding.md and
docs/v0241-native-baseline.md.

Full host test-all exit 0, 326 PASS entries (one new real-source
Win16 probe regression); focused strict C89 compile checks passed.
Evidence logs v0241-host-test-all.log and v0241-host-focus.log.
