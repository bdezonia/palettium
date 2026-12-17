# v0252 — deferred selection and native global event bridge

Continue v0251. RG_VideoTransition is OS-neutral voluntary
selection queue (not lifecycle delay). Exact target generation,
latest focus coalescing, drain before event, post-map route
proof and conditional system producer reopen. Real PM LEAVE
schedules global event, never captures/restores inline.

pal_vdd_switch: qualified VDD/all-device focus (not unrelated
device or execution focus). VMM Schedule_Global_Event 000Eh,
Cancel_Global_Event 0012h; fixed callback EBX current VM,
EDX monotonic ticket. One pending handle, cancel once before
teardown, no cancellation after consumption. Map apply through
existing full fence/capture/restore/arm gate and mandatory
actual route/scope verification. Fatal exceptional bring-up
disposition distinct from private normal PM reply, not desired
production policy. No actual native scheduler scope, full PM
alias closure, real router or public service implementations.
No native task suspension, priority changes or raw grants.

Correction: Win386 Suspend_VM cannot suspend the system VM;
VM_Suspend received for guests is nonvetoable. Do not implement
blanket suspension or pretend lifecycle stop delivered by
queueing a focus request. Actual message mode and lifecycle
remain separate. While the producer drains, retain safe prior
routes and allow system execution to finish; no timeout takeover.

Host tests actual VGA/ET4K map, producer, PM loopback, V86 fence
policy with scheduler and PM proof mocks; actual modeled owner
round trips only at deferred event. GNU as exact byte audits;
native master plan 166. No actual Watcom or Windows execution.
No production DRV or SYSTEM.INI changes, no new probe.

See docs/v0252-vdd-transition.md. Next: private qualified PM
aperture selector instead of mutating shared KERNEL __A000H;
_MapPhysToLinear is session lifetime and _ModifyPageBits is
V86-specific. Verify actual descriptor/page aliases and route
scope before connecting real independent driver operations.
Native page/physical I/O and full lifecycle/public grabber
contracts still needed. Batch native tests, no OEM S3 or VESA.

Validation: full make test-all exit 0, 357 PASS lines before
final consumed-handle bookkeeping refinement. Reran the full
focused video-registers test successfully on final sources,
including proof-failed event delivery/close with no cancellation.
GNU as exact byte/relocation checks, mock native master, GCC
freestanding 32-bit syntax (limits.h/cdecl stand-ins) pass.
These do not replace Watcom/Win386 native execution.
