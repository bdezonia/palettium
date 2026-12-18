# v0276 — qualified routed live physical bytes

## Boundary

Continue v0274 exact-witness mediation and v0275 guarded native
owner instruction retirement; do not introduce a second decoder,
a Windows chipset branch, or a different ownership mechanism.
The native router remains DIRECT-only. This is host qualification
of the staged path, not a newly installable VDD.

The owner-map byte operation now accepts three previously measured
organizations, in addition to sequential A000:

* IBM VGA 256 KiB aligned chain4 (bank zero).
* ET4000AX 1 MiB packed chain4: bank zero and the native v0263
  measured 16-segment mode-2E inventory. Nonzero selectors reuse
  et4k_memory_packed_location without inventing a sequential bank
  scale or a packed read-latch address. Both selector nibbles are
  interpreted separately, according to the actual direction.
* Bank-zero aligned B800 odd/even on the two qualified board
  profiles.

Bank-zero layouts reuse pal_vga_guest_profile_route (v0216-v0221);
only read mode 0 and qualified ordinary replace writes are admitted
for routed bytes. The write effect filters plane candidates by the
observed sequencer mask, updates the exact tracked scratch row and
marks that canonical group before the original guest bus write.
No destination preread, no pipeline register programming or
latch snapshot for replace writes, even at the exact scratch row.
For a guest read, return the actual aperture byte and retain the
actual hardware latches. In particular no assertion about where
a nonzero packed read loads its latches is needed or introduced.
Unqualified capacity, extension inventory, banks, address ranges
or pipeline combinations remain refused. No change to private
nonzero packed emulation or its qualification.

## Shared transport

PAL_VgaLiveIo is a same-device, optional physical-address byte
transport, separate from the A000-relative bulk plane-copy interface.
A pure ready check and single-byte operation are bound once before
seeding the owner map. The binding is retained across owner epochs;
it does not grant any client access. When no transport is attached,
the existing A000 sequential-window callback remains the only
available byte transport. B800 is never converted to an A000 offset.

The Win3.1 bus maps physical B8000h for 8000h bytes once at the
same selected Device_Init stage as the established A000 mapping,
using _MapPhysToLinear with flags zero. The new alias is ring 0,
resident, and disjoint from the 64 KiB A000 alias. Both calls use
the same native service wrapper convention. Zero or FFFFFFFFh
means missing B800 capability; an invalid non-sentinel mapping
faults initialization. No new upper-memory reservation, client
selector, PM mapping, or guest exposure. The B000-B7FF range is
not admitted. Device_Init mapping is host/assembly checked,
not executed under a real VMM for this milestone.

The actual byte uses the same closed all-VM fence, registered
bus, scheduler/scope and producer-drain checks before/after
the operation. The guarded client frame/code proof already in
v0275 remains in force. Bulk save/restore still uses A000 only.
The native hook has no implicit mediated success or retry.

## Host validation

Independent physical model: actual scalar original-view writes
and reads, IBM aligned rows and odd/even paired planes, ET packed
byte view and separately selected segments. Exercise every
packed bank for both directions, both edge rows and all lanes,
including bank-zero selector pair. Compare unmodified destination
planes, immutable owner backing, one byte per event and unchanged
latches on replace writes. Mock packed read latches are an opaque
bus result; this does not qualify a native nonzero packed latch
formula.

Real direct page admissions establish exhausted coverage;
a clean reachable exact scratch row is chosen for aligned routes.
The guarded native-shaped V86 MOV path must retire the last
MEDIATE page without mapping it, preserve unrelated GPR/frame
bytes and latches, and capture/replay exact updated scratch and
VRAM on a two-way owner switch. IBM aligned and ET packed chain4,
IBM and ET odd/even (even and odd byte and masked planes).
Reject unqualified routed pipelines, B000, absent B800 mapping,
overlap, alignment, wrapping, and low alias. Existing sequential
latch-dependent and terminal-guard regressions remain in the suite.

## Next

The byte-level owner mediation and guarded private/live native
completion are now staged for the measured layouts. Next qualify
the actual native router's scheduler and PM-alias/debug/terminal
scope and selected VDD initialization (including resident B800
mapping); only then connect the staged entries. Avoid a synthetic
scope callback. No repeated PALRET/D0 run at this host milestone.
