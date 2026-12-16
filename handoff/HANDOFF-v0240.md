# v0240 — project-wide host/native build validation

User asked for master make and Watcom build commands. Root Makefile
includes existing canonical makefiles/Makefile. New make native-all
runs 35 real native recipes (both donor-free drivers, every retained
Win16/DOS/VxD control, wrapper dependencies not duplicated) plus 99
independent 16-bit/32-bit translation-unit compilation checks, including
all shared C, v0239 image seeding and flat VDD adapter code. make
native-list previews 134 jobs. make check-all runs host tests and then
native-all, sequentially. No runtime source/driver/config change.

Coordinator preflight, explicit recipe inventory, deterministic
shared-source discovery, isolated compile objects, sanitized build
selectors, stale and empty output gates, independent failure reporting,
nonzero aggregate status, build/native-check/NATIVE.LOG. No install/
VM operation. Keep raw failed packer output for evidence. Host mocks
validate all plan paths; actual Watcom binaries absent here.

For the first native build on the user's existing configured toolchain:

    make native-all

Send build/native-check/NATIVE.LOG if there are errors; otherwise
report the final passed/failed count. No Windows tests requested.
Then resume v0239 system-image bootstrap/guest initial state policy.
See docs/v0240-native-master-build.md.

Clean host make test-all exit 0, 325 PASS entries. Final focused
runner/inventory guard checks passed after adding preflight refusal
of an unclassified new recipe. Native-list reports 134 jobs.
Actual native-all preflight correctly refuses missing Watcom here
without modifying outputs. Evidence: v0240-host-focus.log and
v0240-host-test-all.log.
