# v0232 — proven loader boundary, native query next

User v0231 PALCOMP saw splash then "PALMARK v0230: system VM match"
on DOS console, Windows terminated as designed. First actual
native VMM control dispatch, system VM equality and service bridge
proof. Format changes collectively sufficient, individual
necessity not established. Preserve v0231 format, do not demand
many unrelated native boots to bisect it.

v0232 adds --query to original compatibility packer. Input actual
Watcom PALQUERY.386, strict two-object code/data shape and all
three original relocation targets. PALQ32.386 uses same native-proven
one-object LE frame; preserves C body/relative calls, rebases
two state operands to new state, emits matching fixups and DDB
control relocation. Existing PALCOMP output unchanged bit for bit.
No reference drivers used or redistributed.

See docs/v0232-native-query-pack.md. One Enhanced boot with only
PALQ32 (remove PALCOMP startup-stop line), run existing PALVMM.EXE
and send PALVMM.TXT. No popup or forced abort in new query.
Keep same protocol v0229 and helper. No hardware/backend changes,
VDD replacement or S3 OEM acceleration debugging. Native lifecycle
qualification precedes connecting shared production registry.

Full host test-all exit zero, 290 PASS lines. Final focused audit
13 existing LE, 3 marker pack, 5 query pack checks passed; fake-build
cleanup check added after full suite. Actual native query input
repacked, relocation/code-byte comparison in evidence. Native
PALQ32 runtime pending.
