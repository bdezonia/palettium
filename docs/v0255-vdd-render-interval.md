# v0255 — render-operation interval and PM protocol v2

Continue v0254, connecting its bounded physical grant and revoke to
the staged Win16 PM client, Win386 PM subdispatcher, shared producer
and deferred focus selection. No actual production DDI hooks, VDD
link/startup, native permission qualification or installation changes.

## Separate logical ownership from operation admission

Previously the voluntary focus coordinator opened the cooperating
producer as soon as its logical system owner was restored. That would
not be sufficient for a private, revocable PM aperture. The shared
C89 transition coordinator now always leaves the producer **drained**
after binding/applying a selection, even when the system is the new
physical owner. An OS adapter may admit a whole operation only after
opening and verifying the corresponding real route. No chipset
knowledge is added to the shared coordinator.

The Win386 interval binds once to the exact already-fenced aperture
and exact drained map/transition/producer system generation. States:
EMPTY, IDLE, STARTING, ACTIVE, ENDING, terminal FAULT. Do not copy,
rebind or reset a live instance. Local state predicates report only
the coordinator's recorded state, not actual VMM permission proof.

| Phase | Producer | Private descriptor and aperture | Meaning |
| --- | --- | --- | --- |
| IDLE | Drained | Fenced | No direct operation admitted |
| STARTING | Drained until grant verified | May be changing | No normal callback reentry |
| ACTIVE | One exact token, open or draining | Open, current grant | Cooperating producer may perform operation |
| ENDING | Drain and exact completed leave | Revoke in progress | No switch event or normal callback reentry |
| FAULT | Terminal, token retained if uncertain | May be open or contained | No normal resume or retry |

Grant and completion each require external actual resident proofs.
These are not locks or authentication by token. The existing PM
proof authenticates actual selected VDD/cooperating producer identity
and callback serialization. v0254 aperture authority proves actual
hardware/mode and excludes all incompatible routes throughout the
raw interval. Completion proves actual completed bus/bank/cursor/
engine operations, no retained live access, correct hidden-state
accounting and exclusive scope until revocation. There are no
affirmative native callbacks supplied by this iteration.

## Wire format, internal protocol version 2

The six 16-bit register words of the existing bridges are sufficient.
No new assembly instruction, arbitrary address, pointer or guest VM
identifier in a request. Reject the unshipped version 1 admission-only
protocol rather than offer an unchecked compatibility path.

| Word | Request | Reply |
| --- | --- | --- |
| AX | E7AFh | 5052h |
| BX | 504Dh | 504Dh |
| CX | version 2 | version 2, EXCEPT successful ENTER returns private LDT selector |
| DX | HELLO=1, ENTER=2, LEAVE=3 | existing OK/BUSY/DENIED/BAD/FAULT status |
| SI, DI | low/high token, nonzero for LEAVE only | low/high result token |

The HELLO handshake proves protocol shape only, no permissions or
selector. On successful ENTER both a freshly issued nonzero monotonic
32-bit token and the actual private 16-bit selector fit without an
extra round trip. The Win16 C client requires LDT selector, nonzero
index and nonzero RPL; malformed replies or lost transport quarantine.
This is a structural check, NOT independent proof of effective
selector accessibility or base. Client `pal_pm_client_window()`
returns the selector only while locally ACTIVE. Clear it at start of
completion, even if completion fails; retain uncertain token for
diagnostics. A caller must never copy the selector into a persistent
framebuffer pointer or use it beyond the one interval. HELLO/LEAVE,
ordinary refusal and fatal paths never deliver a selector. Native PM
entry cannot omit either the interval or the same associated switcher.
The low-level host test dispatcher can omit switcher for isolation.
Preserve the high GPR words and existing native dispatch/CF behavior.

## Operation and voluntary focus sequence

1. ENTER: check exact associations, idle/drained, no pending focus
   selection, actual logical system owner and token space. If the
   system does not own the logical map, selection is pending, or
   actual route authority is withheld before any mutation, defer.
   v0254 then performs fresh all-VM PTE audit, bounded physical
   grant, descriptor activation and readbacks under actual scope.
   Only after this succeeds do we open the shared producer and
   issue one token; return private selector with that token.
2. Client uses that selector for the synchronous whole operation,
   not per pixel. Staged client is not yet called by a production
   DDI. The real platform must implement qualified physical I/O
   routing, including port operations and all otherwise untracked
   hardware state. No raw port grants are added here.
3. A voluntary VDD focus change during ACTIVE drains *admission*,
   retains the outstanding token/raw grant unchanged, and queues
   the latest exact target. It does not force-release or run a
   switch. An idle pending focus blocks ENTER.
4. LEAVE: only the exact active token with actual completion proof
   may retire the producer. Drain then leave, with ENDING still
   blocking selection even though the token has been cleared.
   Close descriptor then all V86 aperture mappings via v0254
   fence/readback. Only after verified IDLE may PM dispatch
   schedule a global event; a failed revoke never schedules.
5. Deferred event checks interval IDLE and recorded fence before
   map transaction, and again before/after platform route proof.
   The shared selection never reopens the producer. A same-target
   selection still qualifies routes. Further ENTER opens a new
   bounded grant, reusing the private selector, fresh token.
   Switch close/cancel cannot claim completion of an outstanding
   or uncertain raw interval. No forced system VM suspension.

The actual platform must serialize PM callbacks, lifecycle, focus
and deferred event delivery; local phase checks are defense against
inconsistent bookkeeping, not scheduler exclusion. New VM creation
must not inherit a live mapping. Nonvetoable native lifecycle events
cannot simply be queued as voluntary selection. Their actual
route and shutdown policies remain to be implemented.

## Failure

Before map mutation, known refusal can defer without affecting
hardware. Bad/duplicate token or nested ENTER cannot retire or
borrow the exact existing lease. Once effects may exist, report
terminal failure rather than normal success. If no token is
admitted and the producer is drained, explicitly attempt v0254
one-shot containment under verified scope before faulting shared
producer/transition. If scope is lost, containment cannot act.
If any operation might still be live, retain its exact token and
raw mapping in quarantine; no blind revoke under an active producer.
If LEAVE completed but revoke failed, preserve fatal state even
if containment manages to close the pages. A successful containment
does not permit another interval. No retry/resume.

Lost/malformed ENTER reply may leave the server genuinely active;
client exposes no local selector and may not guess the token or
send a blind LEAVE. Lost LEAVE reply may follow successful revoke.
The uncertain local caller must quarantine and use a real platform
terminal disposition, not continue arbitrary system execution.
A release proof refusal retains active token and cannot claim
normal completion. Existing experimental native fatal path is
still bring-up disposition, not final production recovery policy.

## Testing and next steps

The actual portable owner/registry/map/producer/selection and staged
PM client, interval, aperture, switcher and PM dispatcher now run
together in the VGA and ET4000AX host fixtures. Only VMM services,
physical route and completion authority are mocked. Test complete
private mapping per operation, strict drained idle, token rollover,
v1/invalid-selector/old-style response rejection, proof denial,
wrong caller/token, missing interval, lost/malformed replies,
reentry, partial grants/revokes, scope loss, terminal containment,
completion refusal and token exhaustion. Focus tests model
real capture/restore and reverse owner selection, no event until
successful revoke, no automatic open, stale tickets/targets,
unexpected event during ENDING, cancel/close and fatal scheduling.
No physical bus I/O performed by the interval itself. Existing
assembly bridges are unchanged and exact byte audits retained.

Next concrete boundaries:
1. Qualify returned Win16 selector access/limit/type in native PM
   context, then actual memory access with the system-V86 and
   nested/alternate-route exclusion established. Structural reply
   validation alone is not sufficient; PTE readback alone does
   not prove effective PM accessibility or TLB behavior.
2. Implement actual physical port and page/fault routes using
   the existing generic VGA/ET4000 hardware backend, plus
   lifecycle handling before allowing a genuine display client.
   Register shadow and ownership/capture accuracy are mandatory.
3. Hook real render-entry/exit boundaries after those proofs,
   keep operations batched, assess overhead in Enhanced mode.
   Do not map on individual pixel access or optimize by leaving
   raw pages mapped outside an independently qualified interval.

No actual native scheduler/authority/completion proof yet; no
installation of new VDD and no native test request for this
overlay in isolation. Preserve the original C89 driver/renderer
architecture, future Win95/98, no S3 OEM work and no VESA.
