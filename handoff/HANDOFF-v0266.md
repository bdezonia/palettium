# v0266 — configuration episode and requalification gate

Read docs/v0266-configuration-recheck.md. The same hardware-neutral
owner map predicts a configuration boundary, requires the actual
V86 fence before OUT, and keeps stable/reset/blocked configuration
separate from previous dirty coverage. Pending configuration
refuses actual page grants and capture even with known scratch.

The explicit base VGA profile permits blanked synchronous reset
with ordinary Misc/clock programming while fenced. Release itself
gets a fresh fence and checked selector-preserving SEQ/GC refresh.
It touches no aperture, AC/DAC/status, KEY or data registers. IBM
host roundtrip and intermediate/failure tests. This is not native
cross-mode qualification. The ET4000 profile does not claim reset
persistence or a safe extension recheck; extension configuration
is fenced then blocked. Known bank selection remains board-local
and on the prior path. No new OS chipset branches.

Next implement the prospective scratch coverage/admission decision
at page grant AND mapping-register/bank changes, then transparent
mediation for the last clean group or another genuinely qualified
latch mechanism. No hidden reserved capacity, fake proof, or
premature install of the VDD. Full-capacity DOS remains unsolved.
No requested native repeat; see handoff/VALIDATION.md.
