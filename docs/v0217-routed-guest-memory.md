# v0217 — independent CPU byte/latch routing and guest access

## Native v0216 acceptance

Both IBM VGA (256 KiB) and ET4000AX (1 MiB) ADDR reports
passed 16/16 odd-even and 12/12 chain4 location cases, six
no-read control transitions, complete-tag checks, and text
recovery. Both exit 0. All 56 latch samples per board decoded
valid tags. Preserve both raw reports in handoff/evidence.

| Layout | CPU byte row | Loaded latch row |
| --- | --- | --- |
| Both boards, odd-even | off & ~1 | off |
| IBM chain4 | off & ~3 | off |
| ET4K chain4 | off / 4 | off / 4 |

Read map for odd-even is GC04 bit 1 plus CPU parity; eligible
write masks are 5 or A before sequencer map mask. Chain4 uses
CPU low two bits as read plane and write eligibility. Both
prior tags were replaced on every sampled CPU read.

IBM chain4 samples: 6 SAME, 18 OTHER (both priors included).
Both boards odd-even: 16 SAME, 16 OTHER. ET4K chain4: 24 SAME.
In all OTHER cases the latch tag is the original CPU offset.
No retained prior tags or unknown tags. Observations at
representative offsets including the aperture ends; no claim
of bare-metal or arbitrary chipset qualification.

## Implementation

PAL_VgaCpuRoute includes the existing byte address/plane/mask
and an independent latch_address. The explicit packing profile
resolves both; no chipset names in the common implementation.
The ET4K wrapper selects packed chain4 or aligned odd-even,
requires authoritative segmented configuration and zero bank
selectors. Nonzero chained bank scaling remains unresolved.
Native validation is for the 1 MiB ET4K configuration.

A private read mode 0 loads all four bytes from latch_address.
If byte.address differs, it separately fetches the selected
return byte without changing the four new latches; same-row
case requires only four backing reads. Publication is atomic
at the function boundary: a fifth-read failure leaves the
caller's output unchanged and invalidates the saved image.
Existing sequential read/write paths are unchanged except
sharing the backing latch loader.

Chained ordinary replacement write model only: mode 0,
no rotate/function select, no enabled set/reset and full
bit mask. Uses shared ALU and affected-plane logic at the byte
row only. Modeled to preserve prior latches (physical post-write
latches in chained modes not specifically measured yet).
Chained read-mode 1 and other write modes/bit masks refuse
before any backing I/O. Do not silently extrapolate general
chained datapath from sequential qualification.

## OS-neutral guest access boundary

New vga_guest_memory.[ch] connects a per-VM saved image and
decoder to RG_VideoOwner. The decoder is a board-specific pure
callback, consuming authoritative guest registers/extension
state; it selects sequential or routed. Common service
checks private grant on every operation under serialization
and refuses physical owner/unknown layout. It returns distinct
OK, DENIED, UNSUPPORTED and IMAGE_FAULT results. Unsupported
requests are not consumed and must not be silently treated as
success. Backing faults revoke saved permission immediately,
without changing the current physical owner or doing hardware
I/O. The caller owns the slot/image binding, locking, lifecycle
and handling of unsupported accesses. Never bind physical
apertures as private store.

No Windows VMM hooks, guest port emulation, BIOS interception
or grabber yet. All existing production driver/build paths
are unchanged. The DOS diagnostic remains v0216; no repeat
native tests requested at this checkpoint.

Host integration uses actual RG_VideoOwner and composite
capture/restore with mock hardware. While A owns video, B
performs decoded sequential and routed reads and ordinary
replace writes with no physical activity; grant B verifies
both the expected byte row and the distinct latch contents.
A subsequent private A backing fault automatically removes
saved permission and does not revoke B. Host arithmetic
exhaustive over the supported windows; private backing test
exercises four-vs-five reads, rejected modes and fifth-read
failure. Physical qualification of chained post-write latch
behavior and nontrivial ALU modes remains separate.

Next: add original per-VM indexed register/AC/DAC port handling
(using existing access-state shadow) and connect byte memory
service to it; then native qualification of supported trapped
port/memory semantics and public VMM glue. Keep chipset-specific
code limited to mapping and extension ownership, no VESA,
no S3 OEM acceleration debugging.
