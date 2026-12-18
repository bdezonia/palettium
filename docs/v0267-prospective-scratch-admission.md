# v0267 — prospective direct-access admission

## Invariant

The restored owner's immutable backing and monotone canonical
possibly-dirty row-group bitmap establish one way to obtain known
scratch bytes without any aperture read that would destroy latches.
Earlier versions allowed the last clean group to be exposed and
discovered the impossibility of exact capture only at owner switch.
The physical page route must now decide BEFORE it grants such access.

For a qualified restored-owner epoch, the union of prior possible
writes and all currently exposed CPU blocks under their observed
mapping must leave at least one clean canonical group (4KiB per plane).
There is no assigned permanent last page, physical scratch allocation,
new reported capacity, or second renderer. The surviving group depends
on actual prior page and mapping order. This is deliberately sufficient,
conservative evidence: a dirty group can still contain untouched rows,
but is no longer proof from the old backing. A readable backing and
the existing hidden-state, bus, mapping and serialization checks are
still required for eventual capture.

## Shared admission

PAL_VgaOwnerAdmission has four explicit values:

- DIRECT: qualified candidate union leaves a clean group.
- MEDIATE: candidate reach is known, but its union would consume all
  remaining clean groups. The operation needs a different access route.
- UNPROVEN: absent/unseeded/invalid map, missing backing proof,
  invalid block or undecodable row range.
- BLOCKED: pending or unqualified configuration from v0266.

The hardware map constructs a small candidate coverage copy (one
store pointer and 32-byte dirty bitmap), asks its existing pure board
decoder for every exposed/candidate CPU page, unions the projected
inclusive canonical row intervals, and searches only valid installed
groups for a clean witness. No reading backing bytes or the aperture,
no new reservation, no modification to the real bitmap or board state
in prediction. Only DIRECT commits the candidate coverage and active
exposure, forgetting the old exact scratch shadow if that row is now
potentially writable. Commit precedes even the actual mapping attempt:
if the native attempt then fails partially, the conservative possible
write record is not rolled back.

A denied page admission neither changes historical dirty coverage
nor sets the new exposure bit. It also does not artificially restore
a lost scratch shadow. The VDD page route retains the explicit
admission result, and calls the existing owner mapping service ONLY
on DIRECT. Unlike the older missing/unknown-map fallback, no qualified
map means no direct page. Port-only contexts can still operate under
their existing restrictions.

For now MEDIATE, UNPROVEN and BLOCKED take the existing terminal
callback refusal; no safe instruction retirement or deferred work
is falsely reported. The positive host tests can exercise capture
after a denied mapping to verify the preserved ledger. That is NOT
a claim that native Windows can resume a faulting guest after such
a terminal refusal.

## Mapping changes are subject to the same rule

An ordinary VGA mapping/pipeline register can change which canonical
groups all currently mapped CPU pages reach. Forecast the whole union
using the temporarily substituted single standard register byte
(previous shadow restored before return). A board-local extension
decoder also receives a pure prospective normalized data OUT
(effective port, selector including an atomic word's selector, value).
On ET4000 this uses a small local typed copy with the requested
bank; the same qualified sequential/packed decoder handles observed
and hypothetical reach. No bank scale, port or chipset condition in
Windows or in common VGA policy. Unknown prospective extension
routes require closure, not an optimistic positive proof.

If a requested mapping change has a MEDIATE, UNPROVEN or BLOCKED
projection for existing pages, the actual full VMM fence must
succeed BEFORE the actual OUT (including previously implemented
configuration closure rules). It clears only active exposures and
does not mark the hypothetical union. The OUT remains a single
forwarded physical request, then future page faults admit only
safe blocks under observed new mapping. Thus an entire bank/standard
mapping change need not be rejected merely because the formerly mapped
CPU pages together would fill the last clean group. Normal known
bank changes that leave sufficient coverage do not need extra VMM
operations, nor do changes to an independently qualified read bank
that leave write reach unchanged.

Checked post-OUT readback, not the request, is authoritative.
Reproject actual changed reach under the same serialized callback:
if the real value differs in a way that cannot be admitted, do not
commit its hypothetical dirty union. Verify the same actual closure
BEFORE returning to the guest, since no competing writer can
interleave OUT/readback/revocation under the required scope. Known
alternate actual mapping can preserve the previous ledger. A
contradictory/unknown historical observation still loses historical
evidence (and closes old exposed pages); closure cannot launder
unobserved possible writes. Unexpected actual reset/clock/Misc
configuration is not merely a new address range and retains the
blocked/invalidated proof boundary. A failed pre-OUT fence means
no OUT; a failed mandatory post-readback fence means the OUT already
happened but the bus faults with no successful callback completion.
No new native assembly or affirmative default scope callback.

## Tests and measured scope

Both board models successively consume qualified row groups:
- Base VGA sequential 16 pages: first 15 direct; last page MEDIATE.
- Extended sequential four plane-pages: last candidate bank would
  expose all remaining clean groups, so close before bank OUT;
  remap 15 safe pages and deny the last. Exact host save/replay
  from the old final clean group on both boards.
- ET4000 16 packed banks with 16 exposed CPU blocks: final bank's
  candidate UNION consumes four clean canonical groups (not a
  greedy per-block decision). Fence before OUT, admit first 12
  blocks in the final bank, and refuse the first block touching
  the last group. Independent read-bank change remains on fast path.
- A standard chain-to-sequential mapping change with all candidate
  blocks individually qualified would exhaust coverage, so the
  scalar indexed data OUT also gets a pre-fence.
- Requested safe bank whose actual checked value is the last bank:
  no pre-fence, but actual readback requests closure before continuation.
  Failed pre-fence suppresses the OUT; failed post-fence faults
  after the OUT. Unexpected actual clock change loses proof and closes.
- Unknown/no-map/pending configuration do not call the mapper.
  Candidate/refused paths leave the live ledger/board shadow as
  established by real observation. A failed direct mapping attempt
  conservatively records the admitted possible writes. All previous
  layout, reset, latch/image and chipset-independent boundary tests
  continue.

The candidate scan adds bounded CPU work (at most 32 exposed CPU
blocks and the existing bounded 256-group ledger) on mapping
events and direct page admission. Native timing is unmeasured.
No arbitrary native BIOS mode, packed latch, extension reset,
full-capacity guest, PM alias, or real Win386 serialized proof is
newly qualified. No native build/run or production VDD deployment.

## Next engineering boundary: real mediation

A terminal refusal is not a solution to full-capacity DOS. Keep
the shared distinction and work on the actual mediation contract.
The project already records the relevant native documentation in
docs/v0226-video-mapping.md, docs/v0249-vdd-entry.md and
docs/v0257-native-vdd-route.md. Hook_V86_Page gives the page number
and VM handle, retries the instruction on normal return and
explicitly does not give CR2 or an EBP client-frame pointer.
pal_win31_page_byte only consumes an ALREADY-DECODED private byte.
It cannot safely retire the native instruction.

Next establish a documented, bounded native client-state/instruction
access and completion route, or a genuinely qualified alternative to
instruction mediation. Start with exactly one simple, independent
V86 memory event; prove address within reported page, direction,
width, exact data and register/IP completion without executing twice.
Do not split arbitrary words/strings or unvalidated partial execution.
Use host tests and the real period VMM contract first; native
qualification should be bounded and meaningful, not repeat successful
PACKBANK or rely on a guessed EBP/CR2 value.

The hardware-neutral mediated access contract needs actual live latch
semantics, not just a private backing operation. Preserve/obtain the
known scratch witness while the writable region is mediated; exact
writes at a tracked row must supply FINAL affected plane bytes to
pal_vga_scratch_observe, not raw CPU input. Reads must preserve guest
semantics including latch changes. The existing resident A000 64KiB
view alone does not prove access to an arbitrary B800 page or packed
latch route. Reuse qualified hardware projection/pipeline algorithms,
and separately prove any live aperture access or latch-preserving
operation. Eventually the tracked exact scratch row can move/be
updated even when all old backing groups are dirty. No capacity
reduction, fabricated latch bytes, Tseng-specific OS policy or hidden
guest instruction completion. Extend instruction/board coverage only
from evidence.
