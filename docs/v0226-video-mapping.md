# v0226 — video mapping transaction and Win3.1 page boundary

## Shared mapping coordinator

`RG_VideoMap` wraps the existing VM registry/owner as the platform-facing
transaction coordinator. The platform supplies two synchronous functions:

- fence: revoke and verify loss of all guest direct aperture and port
  access before any hardware capture, restore or reset.
- arm: verify coherent **trapped** routes for every VM, for the given
  logical physical owner (or no owner). No raw mapping, untrapped ports,
  asynchronous producer start or guest scheduling is authorized here.

The native caller must stop guest execution and serialize all producers
BEFORE entry, including when fencing might itself fail. It must keep
guest execution stopped on failure. These are callback contracts, not
proof of OS mapping manipulation; current callbacks are host mocks.
No actual VMM service called. No direct mapping qualification claimed.

Initialization requires an idle initialized owner. Init fences then arms
idle routes even with no owner. A successful ownership request follows:

    BUSY -> fence -> owner quiesce/capture/restore -> arm -> READY

Suspend/stop also pass through the coordinator; even background suspend
fences and re-arms the current selected owner. Selection of the already
ready physical owner and release of an already idle owner are no-ops.
Invalid destinations are preflighted without revoking the current
valid route. All outer guest and physical gates are closed in BUSY
or FAULT, including during fence/arm callbacks. The logical owner may
already hold a grant internally during arm but no outer grant exists.

Fence failure does not invoke the owner at all. Capture/restore errors
report the actual owner result. Arm failure attempts a best-effort
second fence and stays faulted even if that succeeds. Neither a failed
fence nor a failed arm proves actual protection; native scheduler must
remain stopped and the adapter must not free backing or resume execution.
No automatic rollback to a previous owner. Explicit recovery fences
again, releases/captures the logical current owner or resets the existing
owner fault, then arms idle trapped routes. No VM is automatically
regranted physical ownership.

A failed fence preceding suspend/stop retains the exact pending
handle/generation and operation inside the coordinator. Recovery fences
again and delivers that pending notification before releasing any other
logical owner and re-arming idle routes. Thus a stopped VM cannot regain
execution eligibility because an earlier fence failed. If capture failed
after delivery, the lifecycle state remains as requested and the lost
snapshot remains invalid. If recovery fails again, still quarantined.
Do not destroy/reuse entries while this transaction is faulted. This
supports non-failable native notifications without pretending a failed
physical revocation succeeded; actual native error policy remains to
be bound.

Use this coordinator, not direct owner or registry select/suspend/stop,
for an active platform. Registry create/publish/ready/resume/destroy are
still caller responsibilities under serialization. New VMs must have
trapped routes established before becoming runnable; destruction must
have routes removed, callbacks canceled and guest association unbound.
Read-only presentation may use registry view only after verifying
mapping READY, and never mutate the image/latches. No cached permission
across unlock; no copying coordinator or registry. Existing lower-level
APIs retained for DOS and independent hardware tests.

## Win3.1 page boundary

The period reference for Hook_V86_Page describes EAX as the page
number, EBX as VM handle; EBP is not a client frame pointer. The
faulting instruction normally runs again after the hook returns.
Consequently a page hook cannot be treated as the already-decoded
byte operation. The platform must validate the actual native ABI
before installing it, identify how to obtain/validate the instruction
and its exact address, or safely defer/suspend the VM until a
qualified mapping is available. A page-number-only callback cannot
supply write data, access width, effective address, or instruction
completion. A V86 page hook is not proof of protected-mode alias
coverage; system VM and all aliases require separate native checks.

`pal_vmm_page.[ch]` classifies A0h..BFh (A0000h..BFFFFh, 4 KiB pages)
using the live mapping gate. It returns NEEDS_DECODE for a valid
private route, NEEDS_PHYSICAL for a live physical owner, DENIED
for missing permissions, OUTSIDE for other page numbers and
BAD_FRAME for malformed input. No I/O, backing access, map changes,
or instruction retirement in this classifier. OUTSIDE is outside
this adapter, not a request to install a mapping.

A separate decoded-byte service checks exact page/address agreement,
direction 0/1, width 1, data and binding identity, then invokes the
existing board guest-memory operation. Read updates latches through
the qualified pipeline, write retains them according to existing
model. Read data changes only on success. Byte HANDLED does not
mean a CPU instruction is safe to retire: future decoder must already
guarantee a single complete independent event. No split word/dword,
string instructions, partial memory operations or guessed client EIP.
Unconsumed and image-fault outcomes are distinct. No fallback to
physical hardware or system null page.

`pal_vmm_guest.[ch]` consolidates the v0225 binding validation so that
both I/O and memory use identical lookup, generation/slot/owner/store
and mapping gates. I/O adapter now takes RG_VideoMap, not the bare
registry, intentionally preventing native consumers from accidentally
bypassing transaction quarantine. Existing encoding logic unchanged.

## Mapping choices

| Route | Current policy |
|---|---|
| Private VGA planes | Decoded byte emulation; no linear map |
| Private truly linear storage | Not yet qualified; a future backend requires address and side-effect proof |
| Physical aperture | NEEDS_PHYSICAL only; no raw map |
| Unsupported/unknown access | Unconsumed; explicit native defer/stop policy required |

Even chain4 replace may load latches on reads or preserve previous
latches on writes; direct mapping of one plane cannot implement this
generally. Speed optimizations must preserve those semantics or use
a separately qualified mode. No VESA, S3 OEM workarounds or general
KEY changes. No windowed DOS/desktop native behavior claim.

## Tests

Standalone mapping mock asserts F before Q/C/R/X and A after the
logical owner result, gates closed under callbacks, no auto-grant on
failure, capture/restore/reset faults and partially armed route cleanup.
Real IBM and ET4K context fixtures pass through mapping gate for I/O
and page requests; classify only without latch mutation, validate
address/width mismatch, read/write the qualified chained byte, retain
latches across write and restore the written byte physically. Mock
fence checks actual I/O and page adapters both deny access during
BUSY. Inject private store read fault and verify unchanged output,
revoked image and subsequent denial. Existing I/O exhaustive tests
continue under the same coordinator. All host-only.

References (interface facts, not copied sample code):
- Peter Norton, Writing Windows Device Drivers (1992),
  pp. 136, 326, Hook_V86_Page:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- David Thielen, Writing Windows Virtual Device Drivers (1993),
  ch. 3, pp. 36–38, hooked page assignment and mapping:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Microsoft KB Q75008, Virtual Display Device I/O Trapping:
  https://jeffpar.github.io/kbarchive/kb/075/Q75008/

Next: native VMM ABI/loader and service boundary. Establish actual
resident code/data and control/test strategy, bootstrap system state,
and safe handling for unresolved native callbacks before enabling
traps/mappings. PALPROBE remains separate loader probe. Matched
VDD/grabber service interface remains necessary before replacing
stock or OEM components.
