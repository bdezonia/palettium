# v0274 — real live sequential owner byte mediation

## New invariant

The v0267 conservative group ledger remains immutable relative to
the restored private backing. It is sufficient, but not necessary,
to keep a whole backing group clean. An independently established
exact four-plane scratch witness can remain valid when its enclosing
group is dirty. This is not a reserved page, reserved VRAM, reduced
reported capacity, or a new backing store.

The same prospective projection for page exposure, ordinary and
extension OUT, and actual checked readback now computes whether
ANY candidate writable CPU block reaches the witness row. DIRECT
is allowed when at least one group remains clean OR the current
exact witness is disjoint from the entire candidate union. Commit
marks the coarse groups, but forgets the exact shadow only when
its actual row is potentially exposed (or its evidence is invalid).
If all groups are dirty and the candidate reaches the only known
row, MEDIATE remains the result. A bank or layout OUT that would
expose that exact row must fence BEFORE forwarding; the post-OUT
readback performs the same check on actual mapping. This keeps
unrelated pages directly accessible even at full dirty coverage.
Unknown mapping/configuration/history still fails closed.

## Hardware-native byte operation (host exercised)

`pal_vga_owner_byte_ready` is a pure decode/preflight;
`pal_vga_owner_byte` is a serialized live byte event. It requires
the exact restored-owner map, qualified observed registers,
direction-specific decode, no active exposed blocks and immutable
backing. No mapping grant, no frame completion. The board-selected
owner-map ops provide a pure exact byte address and optional
latch-snapshot capability. Current adapters admit only verified
sequential A000 64KiB organization. IBM VGA uses page zero;
ET4000AX uses its existing separately checked read/write plane
page decoders and known segmented extension state. No OS-level
bank multiplier, extension port or chipset switch. No B800 view,
banked packed latch assumption, or new upper-memory reservation.

If no exact witness is retained, choose from untouched backing
before the first physical event. An actual read uses the current
physical read window once; it returns the hardware byte and
leaves its real latch changes intact. A write uses the current
physical write window once. It does NOT read the destination first.
Mark the exact affected canonical group dirty, leave the old
private backing unchanged, and update the witness from
`pal_vga_memory_effect` / `pal_vga_scratch_observe` only for
the affected planes of the exact row. Other rows need no latch
snapshot even for dependent ALU writes: the hardware applies
its existing latches. Full-replace scratch writes also need no
snapshot. Both zero-mask and ordinary writes are forwarded once.

When a witness write would depend on unknown old latches, the
bound board invokes the shared bounded latch dump/replay routine.
The exact original four-plane scratch bytes are known before
any aperture read. The routine:
- records the clock byte and selectors, temporarily blanks;
- uses the existing verified sequential mapping and selects
  the appropriate scratch bank;
- dumps the actual old latches through mode 1, reads all four
  bytes, restores and verifies original scratch;
- reconstructs the original latch state LAST using the existing
  read-and-mode-0-repair algorithm (no final aperture readback);
- restores bank, mapping, selectors and checked original clock.

Only then is the original guest write forwarded. Its exact final
affected plane bytes use the saved pre-write latches, not CPU
input or destination contents. Actual live latch changes on reads,
mode 0/1/2/3 writes, and ordinary mode-0 replace are tested with
an independent physical model. Temporary register changes are
outside guest observation and preserve hidden AC/DAC phases.
The extension snapshot adapter checks existing segmented mapping
and observed bank and uses already established KEY; it does not
reacquire KEY, normalize AC, or read status.

Snapshot needs full quiescence, checked synchronous transfers,
and existing sequential-plane hardware capability. Its successful
scratch repairs rely on the same final write-only repair contract
as the original native-qualified plane replay. No new physical
timing or latch behavior is claimed natively; transient scanout
blanking and exact write cost have not been measured.

## Win3.1 staged owner-event connection

`pal_win31_vdd_context_byte` checks current owner, exact registry
generation, width/direction/page, and pure address eligibility.
The caller must prove the actual serialized lifetime and native
retirement scope, including all PM producers and aliases. The
existing real all-VM V86 fence closes and verifies apertures,
then the resident bus independently audits closure, invokes the
shared live algorithm, and audits again before publishing a
read result. No physical mapping grant, no BIOS, no D0, no
instruction decode, no frame manipulation. Fault after attempted
closure/event quarantines bus, access/scratch and owner-map proof.
Late scope loss cannot publish a read or permit blind retry.

This is an intentionally staged decoded-byte entry. The actual
native page callback remains DIRECT-only. v0273's actual checked
client-state once-only publication is not yet connected to the
live owner event. No positive default scope has been added.
Current implementation fences all V86 aliases on each such
byte; later optimize within proven scope, not by skipping
checks. Packed and odd/even live paths remain pending even
though existing direct-only coverage models can identify some
of those physical mappings.

## Validation and next

Host model tests on both IBM VGA and ET4000AX 1MiB reach every
canonical dirty group, retain a true four-byte witness, mediate
dependent and independent writes to the witness and other rows,
preserve independent read/write bank and noncanonical AC/DAC
phase, continue granting disjoint pages, close before a bank OUT
that would reach the witness, then capture and replay the exact
full image and latches across an owner switch. Test wrong generation,
address/page/width, unsupported B800, open mappings, failed fence,
failed mapping setup, failed unblank after snapshot, late read scope
loss and unchanged backing. Generic VDD link must still work without
any chipset source/header.

Next connect this actual live byte transaction to the reusable
native client completion, including terminal handling after a
consumed event, and close the remaining qualified packed/A000
and odd-even/B800 route gaps on their actual hardware premises.
Audit actual scheduler/PM-alias/native callback scope before
enabling MEDIATE in the production hook. Group subsequent native
validation around a meaningful VDD milestone rather than repeat
isolated PALRET testing. No further user-side test requested now.
