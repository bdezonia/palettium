# v0223 — per-VM qualified guest dispatch

## What exists now

The private services are no longer connected by a test-only qualified
decoder. `PAL_VgaGuestVm` is an OS-neutral, caller-allocated per-VM
binding of the existing owner slot, saved image, board profile, byte
memory access, port model and raster clock. It is not a replacement
VDD or CPU instruction emulator.

- IBM VGA uses the generic base-board path (256 KiB qualified profile).
- ET4000AX uses a separate `et4k_guest_vm` adapter (qualified 1 MiB
  profile). Its extension check applies to both memory and port
  dispatch. It reuses the same base VGA memory/port/timing machinery
  and existing bank decoder. Nonzero banks still cannot use routed
  chained access; sequential banks use the independent read/write
  selectors. KEY, mode-control and unqualified extension writes remain
  unsupported. No third-party VDD protocol, VESA or S3 change.

No platform code is required to know the VGA register layout when
dispatching a supported event. The API distinguishes four outcomes:

| Outcome | Meaning | Platform responsibility |
|---|---|---|
| OK | Complete private event consumed | Update guest result / retire instruction only as applicable |
| DENIED | No private grant or unbound/stale identity | Recheck ownership and lifecycle; never automatically access physical hardware |
| UNSUPPORTED | Event not consumed | Route to an explicitly supported higher-level emulation policy or stop/defer safely |
| IMAGE_FAULT | Saved image invalidated | Prevent future grant of damaged snapshot, report/recover explicitly |

Byte IN/OUT, known atomic indexed word OUT and byte memory reads/writes
are admitted; word IN, generic word OUT, dword I/O, string I/O and
memory-width splitting are **not** implemented. Failed IN does not
modify the destination. No physical I/O fallback exists. A live
physical owner is outside this private dispatcher: a future platform
must validate its physical grant, observe hardware operations (including
hidden state and scratch evidence), and serialize them with switches.
Unqualified operations may not be passed through for background VMs.

## Lifecycle and clock

The platform establishes a quiet qualified board configuration and
the corresponding independent saved image, attaches the actual slot
to the owner and binds the same image to a stable (non-copyable)
guest VM object. The binding must be discarded before the slot or
backing is detached/reused. The opaque slot storage/image relationship
is a caller invariant, not inferred from pointer layout. During every
dispatch the owner grant and image/binding identity are checked.
A copied VM object is refused by its self-cookie check.

The owner slot now carries a snapshot serial which changes on saved
image publication or explicit validity updates. After physical capture
or explicit replacement, old virtual timing is no longer authoritative
even if there were no dispatch calls during physical ownership.
The adapter must rebase on the new snapshot; it must not deliberately
keep a binding across serial wrap or detach/reuse. Current unsigned
long serial is a lifecycle marker, not a VM handle or security token.
Initial clock rebase and each subsequent rebase require an explicitly
qualified raster shape, phase and character-clocks-per-platform-tick
rate. Raster status is refused until rebase. Other qualified private
events can proceed without timing.

A rational rate N/D (both 1..65535) preserves sub-character-clock
fractions between advances. The caller supplies elapsed ticks, not a
raw timer count. No frequency is guessed, no wrap is inferred, and
port reads do not advance time. Whole-tick products use modular
doubling, bounded by the frame size. Fractional products fit unsigned
32-bit arithmetic, so a 16-bit C89 compiler needs no 64-bit arithmetic.
No floating point or runtime time source. Platform determines whether
background guests' clocks run or pause, and converts native timer wrap
and elapsed intervals before calling the API.

## Windows adapter boundary (design, not installed code)

The next layer will own the VM-handle to context association, allocate
and release backing via OS-specific facilities, establish serialized
dispatch over scheduler/control notifications, and handle instruction
completion/failure. It must explicitly revoke guest mappings and traps
as required before a physical ownership transaction; only a successful
restore may grant physical video. The saved-plane pipeline is not a
linear CPU page mapping: reads update latches, and writes may affect
multiple planes. Background mappings therefore cannot simply point at
one plane of the saved store.

Before hooking any Win3.1 VMM service, confirm its published contract
and native toolchain/loader behavior. In particular determine the
lifetime and accessibility of a VM control block, I/O trap delivery
and width flags, mapping/page-fault semantics, interrupt/critical
section requirements, and time-source units. Keep OS ABI values in
the Win3.1 adapter, not generic C. PALPROBE still does not claim a
service or install any trap; native loader verification is outstanding.
No Windows DRV, VDD, grabber, install or DOS executable is changed.

Tests exercise the same production dispatch used by a future adapter:
buffered DAC and AC continuation across a real mock physical switch,
sequential and routed private memory, exact latch behavior, per-VM
raster phases, fractional and maximal elapsed conversion, denied live
owner, stale timing after unobserved round trip, explicit snapshot
replacement, width/value refusal, wrong binding, unbind, ET bank and
KEY restrictions, backing and extension fault isolation. Native
qualification limits remain those from v0221/v0222.
