# v0275 — one guarded native owner byte transaction

## Architectural boundary

v0272 established actual isolated Win3.1 native V86 byte MOV
retirement and the actual VMCB frame layout. v0273 extracted its
checked frame/alias and publication layer for private image
events. v0274 implemented the live owner sequential byte/latch/
scratch operation with a real V86 fence and audited resident bus.

v0275 joins those pieces in a single staged native owner entry,
`pal_win31_page_native_owner_instruction`. This is not another
diagnostic and adds no D0 reservation, upper-memory configuration,
chipset-specific Windows rule, native opcode grammar, or production
VDD hook success. Ordinary direct mapping remains a separate route.
The next work uses this shared boundary rather than another
retirement implementation.

The owner hardware map exposes a pure `pal_vga_owner_map_preview`
using the same prospective union and exact witness checks as the
existing commit. A live native instruction is eligible only when
the exact registered current physical owner is established and
the candidate is MEDIATE. DIRECT returns NEEDS_PHYSICAL (classification
only, no mapping or ledger change); unsupported or unproven routes
refuse. Width/address/direction must be recognized by the existing
board-selected live decoder. Production native page router still
accepts DIRECT only; it has no affirmative default native scope.

Private and owner native completion share one internal transaction
and actual conventional code witness, with the private byte event
using the private model and the physical byte event invoking
`pal_win31_vdd_context_byte_checked`. No alternate instruction
decoder, virtual backing substitution or fabricated latch bytes.

## Scope, code and frame proof

The caller must already prove exact V86 callback and VM lifetime,
serialized resident bookkeeping (even on a later fault), exclusion
of all competing writers including PM aliases and IRQ/nested VM
producers, stable instruction RAM, and absence of debugger/
interrupt-shadow semantics that cannot be reproduced. An actual
current VM query by itself does not establish those conditions.
No native EBP or CR2 assumption. The live branch additionally
requires the existing fence scope, drained producer, stable
registry and current/nonreentry scheduler evidence throughout.
Neither proof acquires a lock or makes an unqualified scope true.

Native frame binding and decode retain the v0273 checks. Each
instruction byte has its checked low/high conventional-RAM alias
and physical PFN witness. The new guard additionally retains the
initial physical frame endpoint PFNs (not just the VMCB pointer);
native writable frame pages may have U/S set, and A/D changes
are not incorrectly treated as remapping. Every guarded proof
rechecks current VM, exact registry reference, native pointer,
frame PFNs, actual closed fault-page aliases and original code
bytes/PFNs. The original-frame guard additionally checks every
normalized register/segment, IP and flags against the decode
snapshot. Ordinary scalar byte MOV grammar and explicit RF
authorization remain unchanged. RF was NOT observed in the
actual v0272 native faults; clear remains a host-tested path.

This original-frame guard passes through the live owner event:
- before any attempted VMM closure;
- after the full all-client V86 fence and resident bus acquisition,
  before hardware access;
- after backing witness selection and (if required) bounded
  scratch/latch repair, immediately before the exact original-map
  guest byte. This last pure hardware-side callback is generic,
  not a Windows or chipset dependency;
- after the live event and final audited resident bus end,
  before publishing the result to the client transaction.

A code or frame loss during temporary latch preparation while
the independent hardware scope is still intact can finish exact
scratch repair and latch replay, but must not forward the guest
byte. Actual bus scope loss can instead make the snapshot partial;
both are terminal. No further guest aperture read/write for
verification after the single original byte.

## Guarded native publication

`pal_win31_v86_complete_guarded` uses the same once-only event
and exact frame proof as the original shared completion. It
requires a real external guard (no NULL success). After the event,
verify the original frame and closure again, then publish only
the permissible destination GPR byte and optionally RF clear,
with IP LAST. Verify each exact intermediate normalized frame,
closed aliases and guard before attempting another native store.
A dropped destination or flag store cannot be followed by IP
advance. Final readback and scope/code check are mandatory even
after actual IP publication. A late failure is not a rollback:
some stores, including IP, may already have occurred.

The isolated PALRET consumer retains the original completion
entry and publication contract, including unchanged protocol
and control layout; no need to rebuild/run PALRET now. The
private native instruction adapter now also uses the guarded
path, and existing host probe and private-image tests remain.
Its TERMINAL result still requires the caller to take terminal
disposition; private image failures use their existing invalidation.

## Terminal physical event and logical gates

If completion refuses before invocation, there is no physical
event. If the shared event callback was invoked but subsequent
proof, fence, byte, latch snapshot or publication fails, the
owner native entry conservatively treats that as TERMINAL, even
when the original guest byte was suppressed. The callback may
not be retried or converted into a direct map. The resident
context quarantines bus, access phase, scratch and owner-map
evidence; new OS-neutral `rg_video_map_quarantine` latches the
logical route gate, so even private map lookups and producer
admission through that gate cannot claim readiness. This is
resident fault bookkeeping only, not actual native revocation,
VM halt, registry destruction, capture, rollback, implicit reset
or schedule request. Real OS terminal disposition is still
mandatory; software cannot promise that raw aliases are closed
if the underlying scheduler or VMM authority was lost.

## Validation

Independent physical host model exercises actual live sequential
A000 operations on IBM VGA and ET4000AX 1MiB with independent
read and write banks, including a mode-1 write to the last clean
scratch witness (13 internal writes plus exactly one guest write),
real read into AH with authorized RF clear and exact IP/register
values, and exact capture/replay after normal ownership switching.
The private backing remains immutable until capture. Pure
MEDIATION forecast and refusals leave all mappings/coverage/
witness/frame unchanged.

Inject actual code-byte change, register change, frame PFN change,
code PFN change, closure loss and scope loss during the real VMM
fence (no physical byte) and after the original physical byte
(exactly one, no client publication). Inject code loss during the
temporary latch snapshot (repair/replay exact, no guest byte).
Inject dropped destination/flags/IP stores and late proof loss
both before and after IP publication. No success or retry,
logical map and resident bus latched faulted. Wrong generation,
current VM, scope, RF, code alias, page, unsupported instruction
and pure DIRECT candidate refuse before event. Existing generic
VDD link without chipset source/header remains a requirement.

Current hardware admission remains limited to sequential A000.
No actual Watcom build or v0275 Windows runtime is claimed.
Native production router still DIRECT-only, actual scope producer
and PM alias proof not yet bound, full packed and odd/even live
mediation not yet complete. Native v0272 result remains the
only qualified native retirement evidence. The next milestone
should extend actual live packed/odd-even access on the established
hardware premises (board route and proven B800 transport, no
synthetic latch guess), then bind qualified actual native scope,
terminal disposition, and both staged owner/private paths at
the real router. Group meaningful native validation there;
no repeat D0 or PALRET requested.
