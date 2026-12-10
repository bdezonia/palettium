# v0222 — observed native capability profiles

Accepted user-supplied v0221 PALVCTX QUAL reports preserved
verbatim in handoff/evidence/v0221-{IBM,ET4K}-QUAL.TXT.
Both v0221 headers, capacity and text recovery checked.
Combined with native v0216 ADDR evidence, these support
explicit tested-configuration profiles rather than global
assumptions about every physical or emulated board.

## Evidence

| Observation | IBM VGA 256 KiB (86Box) | ET4000AX 1024 KiB (86Box) |
| --- | --- | --- |
| Sections completed | 5/5 | 6/6 |
| Text restore / exit | 03 page 0 / 0 | 03 page 0 / 0 |
| DAC partial prefix 1/2 | unchanged 0B,1B,2B | unchanged 0B,1B,2B |
| DAC full triplet | 07,31,17 | 07,31,17 |
| DAC write-readdress abort | unchanged 0B,1B,2B | unchanged 0B,1B,2B |
| Mask preservation samples | 19/19 | 19/19 |
| AC status reset | PASS | PASS |
| Odd/even write latch retention | 4/4 | 4/4 |
| Chain4 write latch retention | 4/4 | 4/4 |
| VR without DE | 0 / 400000 | 0 / 400000 |
| Bit7 inverse VR | 12310 / 400000 | 400000 / 400000 |

IBM bit7-complement counts equal the number of samples with
VR set, so bit7 was zero throughout this sample. ET bit7 is
inverse VR throughout. Both show DE and VR transitions in
unblanked and blanked conditions; screen-off does not stop
observed raster progression. This does not establish a
refresh frequency or cycle-exact active/blanking thresholds
from polling sample counts.

All eight ET KEY sequences returned status0=10, mode-control
readback FF, AC16 before/after 00/80, reenabled 80, and
3CD trial 10 read back 10. Baseline AC16=00, bank=00 restored.
The supposed disable sequence did not block the AC16 write
oracle, nor change observable bank access in this test.
This is a negative observation, not proof KEY is nonexistent,
nor that every protected register, mono alias, reset or
partially tracked KEY state is freely accessible on actual
ET4000AX boards. Do NOT consume arbitrary KEY operations as
no-ops. Existing conservative known-enabled context boundary
remains. No further native test requested for this checkpoint.

## Reusable capability selection

vga_guest_profile.[ch] provides an explicit named profile
lookup, requiring caller-selected tested configuration and
matching installed capacity. The presets are data, not chip
detection. No preset selected if unknown/mismatched, and
the smaller ET capacities are not silently assigned the
v0221 1024 KiB result. Existing generic hardware helpers
remain usable when their capabilities are independently
established. Fields:

- DAC commit policy: TRIPLET for both tested profiles.
  Generic immediate-component and unknown policies remain.
- Status bit7 policy: ZERO (IBM) or INVERSE_VR (ET).
  The shared virtual timing provider owns the bit generation;
  no second raster clock or chipset-specific timing code.
- Chain4 byte-location layout: ALIGNED (IBM) or PACKED (ET).
  Both use aligned odd/even per v0216 native evidence.
- Routed ordinary replace writes: qualified within the
  bank-zero BIOS 03/13 subset; no expansion to chained ALU,
  masked writes, read mode 1 or nonzero bank addressing.

pal_vga_guest_profile_ports initializes the per-VM timing
and port model from one capability object; timing initialization
now requires explicit bit7 policy (unknown enum refused).
Status phase stays independent of SR1 blanking. Other bits
still synthetic zero. Caller supplies a qualified normalized
raster shape and elapsed character clocks, not a hardware
frequency guessed from these measurements.

pal_vga_guest_profile_route chooses a qualified chain layout
and checks the routed ordinary replace permission. The board
adapter remains responsible for sequential banking/eligibility
and bank-zero extension state. No physical I/O in either
helper. Existing lower-level primitives for other qualified
board configurations remain intact.

## Integration tests

Host tests use exact v0221 triplet DAC policy in the actual
owner-manager round trips, with buffered physical mock during
capture and restore. An incomplete private RGB pair leaves
saved palette unchanged, remains uncommitted after grant,
then commits the full RGB when the last byte reaches hardware.
Both boards use measured profile routing and independent
AC restoration. The generic immediate and triplet model
tests are retained.

Run every character clock in a 525-line synthetic profile
with alternating screen-off bit and check status output differs
only by qualified bit7 policy. Check profile refusal for wrong
capacity, unknown board, invalid bit7, disabled routed writes,
and unqualified masked write. Separate owner-gated status tests
exercise both profiles and failed/nonowner access.

No production Windows driver change, no new DOS utility.
Next: integrate the actual guest decoding, clock and trap
service boundaries with public Windows VMM interfaces; retain
PALPROBE native loader milestone. No VESA, no OEM S3 workaround,
preserve reusable C89 and donor-independent build.
