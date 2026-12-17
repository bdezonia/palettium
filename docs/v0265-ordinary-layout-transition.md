# v0265 — retain scratch provenance across ordinary layout transitions

## Problem and invariant

v0261–64 kept a monotone union of canonical rows possibly modified by
physical owner pages. The active exposure mask also remained monotone
because ordinary pages were never revoked until an ownership switch.
A BIOS-like change from A000 sequential/chained addressing to B800
odd/even addressing could make an already granted A000 block impossible
to decode before the new register set was fully programmed. Losing the
entire scratch ledger in that intermediate state was overly pessimistic
if all existing direct writable mappings could actually be closed.

Do not clear the previous dirty-row union or pretend an old backing
has become current again. Distinguish:

* The lifetime of the immutable, verified restored owner's backing.
  Possible old writes remain dirty until the next successful restore.
* The set of currently exposed writable CPU blocks. This can shrink
  to zero **only** after real aperture revocation and readback under
  the established serialized owner scope. New demand mappings mark
  their actual qualified ranges against the same backing/ledger.

## Connected implementation

The common VGA owner map previews ordinary SEQ02–04 and GC00–08
register data writes, including atomic indexed word OUT and selected
byte-data OUT. Only while there are active grants and retained
coverage, reuse the chipset's existing pure row decoder with the
single hypothetical standard register byte. Restore the shadow byte
before returning. No I/O, allocation, full register image copy,
modification to the dirty ledger, access grant or chipset assumption
in the prediction. Rows callbacks must be pure for such a candidate
snapshot as well as for an observed snapshot. If every existing block
still has a qualified range, keep the fast owner demand-mapping route;
actual readback/observation still marks real ranges after OUT. In
particular ordinary bank changes remain in the board observer and do
not take this prospective standard-register fence path.

If any existing block would become undecodable, the Windows resident
port adapter invokes the existing `pal_win31_vdd_fence_v86` BEFORE
issuing the requested physical OUT, while the serialized callback is
busy. This uses real native-shaped VMM roster validation, full aperture
revocation and trap requests, fresh high and current-low V86 PTE
readback, current VM and physical owner association. Only complete
success calls `pal_vga_owner_map_closed`, clearing the ACTIVE exposure
mask but retaining the dirty bitmap, backing identity, and known
scratch bytes. No owner switch, no new native assembly/shims, no
register write or memory access from the common prediction. The
original atomic word OUT remains atomic. Subsequent ordinary mapping
changes without direct exposure cannot mark new rows until an actual
demand page is granted. Old dirtiness is retained even if the same
page is later mapped in another address organization.

Partial/failed VMM revocation, readback or owner/current scope check
before OUT suppresses the requested hardware write, invalidates
access and scratch/coverage, and faults the physical bus. No retry,
no optimistic completion. The existing native trapped-I/O failure
path must terminally dispose of the callback. A contradictory observed
selector or unqualified event still loses coverage; track whether
there has EVER been exposure this owner epoch even if the active
mask is now closed. This prevents retroactive laundering of possible
prior writes. The post-OUT observer continues using actual register
readback rather than accepting prospective values as fact.

## Deliberate boundaries

This is only ordinary standard VGA layout/pipeline reprogramming.
Sequencer reset, Misc Output/clock transitions, chipset extension
configuration, unobserved operations and asynchronous hardware
writers still need separate qualified state-revalidation and mode
transition handling. Do not infer a complete BIOS INT10 transition
from changing three VGA fields. If a guest requests a page while the
layout is still unsupported, the present fallback permits the old
physical route but destroys scratch provenance, so later capture
refuses. Full-capacity guests can still exhaust all clean rows. A
complete protection/mediation policy is needed before admitting
unrestricted foreground DOS. No fixed invisible address, hidden
capacity reduction or private renderer lease is introduced.

Native VMM/PM alias and scheduler exclusion remain the required
external scope proof from earlier milestones. The V86 fence alone is
not proof of PM revocation, real Win386 serialization or native
runtime eligibility. This version tests the connected C path in the
strict VMM/register/plane host model, not live Windows. The fast path
avoids extra VMM operations for a still-qualified layout or ordinary
bank switch; prospective decoding itself adds bounded CPU work when
changed standard mapping/pipeline registers have exposed pages.
Performance under a real selected VDD has not been measured.

## Host evidence and portability correction

Both IBM VGA and ET4000AX 1MiB models run the same standard-register
transition through actual-shaped port and page callbacks: mutate in
A000, perform a qualified same-aperture transition without a fence,
close both VM apertures before changing GC06 to B800, program the
intermediate register state, map B900, modify another row, and switch
away/back with exact VRAM/latches. Old dirty rows remain dirty. Test
atomic word and scalar selected data OUT, incomplete low-alias PTE
readback, failed VMM modify, unsupported interim page access,
contradictory read after closure, and full packed coverage exhaustion.
The `nm` base-only independence guard remains strict. User's Ubuntu
compiler inserted `__stack_chk_fail` in the host relocatable link;
allow the two specifically named compiler stack-protection runtime
symbols (including `_local`); no arbitrary symbol-prefix exemption.
The corrected guard passes both default and explicit strong stack
protection. The maintainer reported the corrected build working.

## Next shared steps

Requalify mapping state after ordinary synchronous reset or explicit
configuration transition while the aperture is closed. Use checked
board-specific state revalidation only via hardware-layer contracts;
no synthetic positive proof, and no register reads that would destroy
AC/DAC phases or latch contents. Then connect a genuine scratch
protection/mediation gate to page grant decisions when the ledger
would be exhausted. Do not make such a protection depend on Tseng
bank numbers or one mode; only the row projection is hardware-specific.
The normal shared ownership path and donor-free driver are unchanged.
