# v0264 — native-qualified packed physical owner map

Read docs/v0264-packed-owner-map.md and the exact native v0263 report
handoff/evidence/v0263-ET4K-PACKBANK.TXT: 16/16 packed banks, 2048/2048
reads, 1024 independent writes, 4096/4096 initial and final raw tags,
text recovered, exit 0. No need to repeat that qualification.

Only ET4000 hardware-side byte-location and owner-range decoding use
the verified nonzero packed bank scale and measured 1MiB ordinary
replace configuration. Win31 VDD, common VGA policy and display-driver
sources unchanged. The test does not establish nonzero packed latch
behavior; the private routed I/O path remains conservative. Explicit
profile and exact measured extended configuration required for new
reachability, no inference across other capacities or hardware.

Host tests cover all packed locations, independent bank nibbles,
actual-shaped owner port/page capture/replay across high banks, full
VRAM writability exhaustion, and fail-closed state changes. See
handoff/VALIDATION.md. No native v0264 build/runtime requested.

Next return to generic mode-transition and full-capacity DOS scratch
protection/mediation. Do not repeat CR22, PACKBANK or other accepted
native diagnostics. No production independent VDD yet, no VESA, no
private selector protocol, no board-specific Windows rules.
