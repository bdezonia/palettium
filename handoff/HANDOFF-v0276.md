# v0276 — staged routed live physical owner bytes

Read docs/v0276-routed-live-byte.md plus v0275 and v0274.
Actual isolated native PALRET PASS remains v0272.
Qualified same-device live owner byte decoder now supports
IBM aligned chain4, ET4K 1 MiB bank-zero and measured nonzero
packed mode-2E segments (direction-specific bank), and bank-zero
B800 odd/even on both profiles. Shared exact witness/write effect,
real bus read (no speculative packed latch formula), unchanged
guarded native instruction transaction. New optional absolute
scalar transport attaches to the existing same-device A000
bulk plane I/O; B800 resident 32KiB alias mapped in Device_Init,
no upper-memory reservation/client grant. Missing B800 alias
leaves A000 usable, invalid or overlapping alias fails closed.

Host physical and native-shaped frame models, real direct page
coverage, exact MEDIATE write/read, untouched backing, scratch
and latch preservation through owner switch. Not native runtime.
A000 bulk and sequential live paths remain intact. No new D0
dependency, no new user runtime test requested.

Next: actual native scheduler/PM-alias/debug proof, terminal
disposition and selected VDD initialization/real VMM resident
mapping validation, THEN route guarded native owner/private
entry points. Production callback remains DIRECT-only. Keep OS
mechanism shared and hardware profiles separate.
