# v0266 — closed-aperture configuration requalification

## Why configuration is different from ordinary layout changes

v0265 proved that old possible-write history need not be discarded
when an ordinary mapping change closes existing V86 pages before
the OUT. It did not establish whether mapping registers or board
extension state stay valid across sequencer reset, clock/Misc Output
changes, or other configuration writes. Reopening pages on the old
shadow after one of those events is not evidence of valid reach.

Keep the existing immutable saved backing, cumulative dirty groups,
and active exposure mask. Add a distinct shared configuration state:
STABLE, RESET (admitted blanked synchronous reset in progress),
BLOCKED (not requalifiable within the backing epoch). This state
is not the same as register-shadow validity or coverage availability.
It survives ordinary register writes and bank changes until a checked
release or a successful new restored-owner epoch. No permanent
scratch address, hidden VRAM reduction or second rendering route.

## Connected path

* The common hardware owner map classifies actual scalar and indexed
  word OUTs using the pre-event selector/AC state. Standard blank-bit
  changes, ordinary pipeline writes which keep qualified reach,
  ordinary indexed selections and recognized non-configuration
  extension data operations do not start configuration episodes.
  The latter is an explicit pure hardware callback with the effective
  selector (including an atomic word's index); Windows does not know
  the bank port or the chipset.
* Before entering a configuration episode, even with no recorded
  exposure, the OS adapter invokes the same complete V86 fence
  (roster, local trap requests, denial, fresh high/low PTE readback,
  current physical owner). Verified closure clears active exposures
  only. A failed or partial fence suppresses the real OUT and faults
  the physical bus. The requested word OUT is still one atomic OUT.
* Preparation after closure suspends mappings for the admitted
  synchronous-reset sequence; unqualified reset forms, clock/Misc
  changes outside the admitted sequence, unblanking while held,
  or an unrecognized extension configuration write block this epoch.
  The actual port operation may still be forwarded under the existing
  serialized callback. An unknown/contradictory observation retains
  the previous loss rules and cannot turn a blocked episode stable.
* The common exposure bookkeeping rejects pending configuration,
  and the native page route checks that result before calling the
  actual mapping service. A pending/blocked configuration returns the
  existing terminal refusal (not an optimistic mapping or virtual
  deferred page-fault completion). Capture likewise refuses after
  establishing its quiet boundary but before any aperture operation,
  even if the old scratch bytes were still known.
* A synchronous release on an admitted profile gets a NEW physical
  fence in THAT callback, even though there are no active exposures.
  Only actual running SR0 readback can trigger requalification, not
  the request or the selector half of a word OUT. Read back Misc and
  active CRTC selector; perform checked indexed readback of all five
  ordinary sequencer fields and nine ordinary graphics-controller
  fields, restoring and verifying each original selector. Require
  running sequencer and screen blanking. There are no register DATA
  writes in this refresh, aperture reads/writes, AC/status reads,
  DAC reads/writes, or additional KEY accesses. Readback of the
  actual state replaces the mapping shadow; no palette-image copy.
  A refresh transport failure attempts selector restoration and
  faults the physical bus; no grant or subsequent capture.
* A successful refresh returns STABLE. New direct mapping still needs
  ordinary qualified row decoding/coverage and the native page grant
  proof from previous versions; the old dirty-row history remains
  dirty. The refresh does not itself map a page, capture latches,
  restore hidden phases or change ownership.

## Hardware boundary and deliberate limits

The explicit 86Box IBM VGA 256 KiB binding opts in to standard-only
blanked synchronous reset requalification. This follows the existing
base register replay ordering, same-board standard-only VRAM
organization and earlier controlled DOS context qualification.
v0266 exercises the connected reset/clock sequence in the host model,
including a deliberately hypothetical reset-related GC mapping change.
It does NOT constitute a new native qualification of arbitrary timing
changes, asynchronous reset, hidden phases during every BIOS
sequence, or live Win386 guest access.

An extension board must establish its own reset persistence or
fresh extension-state proof before opting in; the ability to read the
standard VGA registers is insufficient. The ET4000AX backend currently
has no such qualification. v0221/22 recorded the lack of a reliable
native KEY protection oracle and explicitly did not qualify reset
persistence; the composite context uses a separate verified KEY hook
at its quiet boundary. Do not invoke that hook in a live owner port
callback or treat bank readback as proof of the extension configuration.
ET4000 continues to admit the existing observed non-configuration
bank-selection path, but a reset/configuration episode is blocked
and cannot start new direct mapping or capture. Unknown extension
configuration is fenced before OUT, not silently accepted as a supported
mode. No extension replay added. No chipset logic in Windows.

This is a staged policy boundary, not a general BIOS mode setter or
complete DOS application compatibility claim. Existing fallback for
unqualified ordinary layout exposure (outside a recognized configuration
episode), a missing/unseeded map or already-invalid shadow remains.
Full-capacity sequential or packed access can still exhaust the
scratch ledger; known bank changes still use existing mapping
observation rather than the new configuration fence. Arbitrary
unobserved writes, IRQ producers, PM aliases and real VMM serialization
remain outside this host proof. New reset/extension evidence, if
needed, should come from a bounded meaningful native qualification,
not a synthetic callback that always returns success.

## Verified cases

The actual-shaped IBM host port/page callbacks exercise A000 writes,
screen blanking, reset entry, Misc/clock changes while closed, ordinary
pipeline changes, fresh release fence and selector-preserving checked
readback. The mock intentionally changes GC06 on release to prove that
actual refreshed fields determine subsequent B900 coverage. Dirty A000
and B900 rows survive exact VRAM/latch save/restore; pending AC and DAC
transactions complete correctly afterward. Entry/release byte and word
forms, blank-only fast path, no recorded exposures, failed VMM close,
failed fresh low-alias readback, dropped selector and dropped release,
pending capture even with known scratch, mid-reset page fault and
unqualified reset forms are covered.

ET4000 host tests verify closure precedes reset/extension OUT,
the lack of extension proof prevents standard-only recovery, and
the path never re-enables KEY or performs an aperture probe.
All previous map, bank, latch, image and base-only link guards remain.

## Next architectural priority

Build a hardware-neutral prospective coverage/grant decision before
direct page mapping or a bank/layout change would consume the last
clean canonical scratch group. Distinguish directly admissible,
requires revocation/mediation, and unsupported/unknown without
silently losing evidence. Use existing exact private guest
read/write decoding and the VMM fault boundary where their instruction
and latch semantics can actually be proved. In particular the existing
Hook_V86_Page supplies only page number/VM handle, NOT an instruction,
byte address, access direction or write data (pal_vmm_page.h).
Do not equate a decoded private byte operation with native instruction
retirement or replay. A terminal refusal alone
is NOT full-capacity DOS support; the long-term solution must handle
the protected range transparently, including read-induced latches,
or use another genuinely qualified hardware mechanism. Avoid a fixed
reservation or artificial capacity reduction. The same projection
boundary applies to every backend. Revisit extension reset recovery
when a concrete qualified hardware readback contract is available;
do not allow it to drive the shared architecture.
