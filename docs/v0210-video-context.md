# v0210 — Composite ownership transaction

## Native qualification received

The supplied v0209 ACCESS runs passed 24/24 each on 86Box IBM VGA
(256 KiB) and ET4000AX (1024 KiB). Both restored mode 03 page 0 and
exited zero. ET4000 saved CR32–37 28,00,08,00,43,0F, SR06–07 00,FC,
AC16 00 and 3CD 32; the pre-replay inventory matched apart from
3CD 00. See the original reports in handoff/evidence. These are
same-mode tests of the hidden phases and bank selector, not native
cross-mode ownership tests. Earlier v0206 IBM and v0207 ET4000
full-plane/latch qualification remains unchanged.

The native Watcom W124 warning in et4k_state.c was a redundant
upper-bound check on 16-bit unsigned. Use limits.h and conditionally
compile it only when UINT_MAX exceeds 65535; retain the wide-host
oversized-transfer regression. No behavior change on DOS.

## One shared transaction, not a second renderer

PAL_VgaContextIo is a stable same-device adapter. A context image
contains base register/DAC contents, hidden access phases, latches,
a plane-major private store, a scratch address and optional opaque
chipset inventory. Client allocation and serialization are outside
the hardware module. The base adapter requires exactly 256 KiB
and no extension callbacks. ET4000AX binds the same transaction
to its existing 256/512/1024 KiB banked-plane functions. It supplies
an explicit KEY hook because base synchronous reset can invalidate
KEY access. The caller must implement/verify the hook against the
actual board; no assumed unlock or renderer cache synchronization.

The RG_VideoOwner policy from v0203 is unchanged. A platform
adapter invokes the following under exclusive serialization with
ordinary clients revoked:

1. Quiesce all asynchronous producers and stop I/O.
2. Refuse capture if scratch bytes or access shadow are unknown.
3. Save access shadow and normalized register/DAC image; blank.
4. Capture extension inventory if present, full planes and latches.
   Only successful capture marks the image valid. The hardware
   remains blanked and normalized, not directly resumable.
5. Restore destination from a valid same-binding image. Check
   backing scratch readability before hardware mutation. Replay
   base registers while blank, re-establish KEY, verify matching
   extension configuration, restore destination bank selectors.
6. Restore and verify planes; reconstruct latches as final memory
   operation. Replay hidden AC/DAC phase last, then restore the
   original clock blank bit using sequencer-only accesses.
7. Publish restored scratch evidence and access shadow while clients
   are still revoked. Only the owner manager may grant the target.

Capture/restore failure faults the owner; there is no automatic
rollback or grant. A failed capture invalidates outgoing image.
A failed restore does not mutate the private saved image. If an
extension guard fails after base replay, hardware may already be
modified, but no plane replay or grant is allowed. This is NOT a
general-purpose safe arbitrary timing replay: the adapter must
admit only known safe board configurations/transitions beforehand.
No extension timing/config writes are added.

## Scratch provenance

A VGA read loads the latches, so discovering the original scratch
bytes with an aperture read is too late. PAL_VgaScratchShadow keeps
four authoritative bytes and a known-plane mask for one canonical
plane address. It can be seeded from the private backing after
successful restore. A resolved write at that address updates the
known bytes; affected planes with unknown resulting bytes lose
knowledge. Unresolved address, alias or bypassed access requires
explicit invalidation. Other resolved addresses do not affect it.
Raw CPU byte writes are insufficient: VGA write modes, map masks,
set/reset, bit masks, address organization and latches can alter
the result. The new interface is bookkeeping, not a VGA pipeline
emulator, and assumes no unoccupied offscreen address. Future
trapping/emulation must supply the exact resolved effects or
invalidate knowledge. An untracked native client is not yet an
eligible context.

## Validation and next milestone

The actual composite code is exercised through the unchanged
RG_VideoOwner in a strict host port/plane model. Independent
images cover IBM 256 KiB and ET4000AX 256/512/1024 KiB, text versus
chain-4 register organizations, changed VRAM/scratch/latches,
unequal banks, blank versus unblank, partially completed DAC
and AC transactions, DAC wrap and resumed guest writes. The
model drops KEY on synchronous reset. Guards exercise wrong
binding, unknown scratch, private backing read/write failure,
final unblank failure and extension mismatch. No physical grant
on any failure. These are host tests, not native cross-mode or
Windows VDD validation. No production driver, DOS probe or
resource build changes (apart from the warning correction).

Next: standalone composite qualification with controlled known
scratch and same-mode initial tests, then explicitly qualify
supported cross-mode timing transitions. In parallel with that
architecture, implement/validate exact write-effect resolution
and the Windows VMM mapping/trapping adapter against public
contracts; native PALPROBE loader test remains pending. Keep
original resources default, preserve C89 and platform isolation,
S3Accel=0 in Enhanced mode and no VESA or proprietary OEM VDD
acceleration debugging. Do not claim native DOS windowing,
grabber or independent VDD support yet.

Host test-all: exit 0, 256 PASS lines. Focused register/context
regression also passed ASan/UBSan (leak detection disabled).
