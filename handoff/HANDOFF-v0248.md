# v0248 — native resource binding, compile-only

Continue v0247. v0245 and v0246 native tests remain accepted.
Do not repeat them. No changes to production DRV or configuration.

New pal_vdd_resource_native.[ch] connects the v0247 policy to
seven fixed Win386 VMM shims in palvressvc.asm. Both control phases
verify reported Win386 ABI 030Ah and actual system VM identity.
Require real resident DDB/board/decode attestation; there is no
affirmative default. Exact partial resource counts remain; terminal
errors require startup abort by the future actual DDB entry. Fixed
resident callback symbols intentionally unresolved: no dummy page
fault/I/O handler, no DDB, no loadable .386. No producer fence or
hardware authorization. Get_DDB is a Windows 95 service, not 3.1;
do not substitute undocumented DDB-list enumeration. See
docs/v0248-native-resource-bindings.md.

Native master adds compile-only C and assembly jobs (151 total).
Focused strict C89 host tests and independent GNU as source-byte
and relocation audit pass. Actual Watcom unavailable here; do not
claim compiled OMF, actual LE link or Windows VMM runtime success.
No new native test or installation.

Next milestone: DDB/control and exact service ABI, genuine board
decode proof, real page and port callback disposition, scheduler
and PM producer fences. Preserve reusable owner, mapper, hardware
and Win16 contracts. Only after these prerequisites consider the
first controlled replacement VDD integration. No OEM S3 acceleration
or VESA work.

Validation: full make test-all exit 0, 345 PASS lines. 32-bit
freestanding GCC syntax/size assertions pass using a minimal
limits.h stand-in (host has no 32-bit libc headers). No actual
Watcom toolchain or VMM execution. Evidence in handoff/evidence.
