# v0203 — shared exclusive video-ownership policy

## Why this is a separate layer

The current RG_Device/RG_VramOps abstraction describes how to draw into
a surface. RG_Hardware describes how to initialize a chipset and bind a
surface. Neither represents a complete physical video context belonging
to a VM. A full context may include:

- VGA registers, register-index and flip-flop state, DAC state and
  palette, text/font planes, display start and cursor registers;
- extended chipset registers, read/write bank selectors, aperture and
  memory mapping, installed VRAM (including offscreen memory);
- optional accelerator state and pending operations, cached register
  or bank values, software cursor and other asynchronous producers.

The actual inventory and save/restore ordering depend on the hardware.
Do not equate the currently visible framebuffer to the complete state,
and do not assume all registers are readable or safe to replay. Some
state must be tracked in software by the hardware/virtualization layer.
No field layout for a real VGA/SVGA snapshot is prescribed in v0203.

The independent module common/rg_video_owner.c is portable C89, with
no allocation, OS handles, renderer calls, I/O, VMM services or chipset
knowledge. It is intended for sharing among OS adapters, not compiled
into any production driver or the loader probe yet. Public declarations
are in include/rg_video_owner.h.

## Contract and lifetime

One manager per physical video adapter. A separate caller-owned context
and opaque complete saved-image storage per client (system VM or DOS VM).
There are no embedded pointers to huge VRAM arrays in the manager; the
adapter supplies backing storage and can use banked access, selectors or
32-bit mapped memory as appropriate. Backup storage must not alias another
context or the physical aperture. Allocation and freeing are adapter
responsibilities. Contexts must remain alive while attached; a live
manager must not be copied, reset, or destroyed with attached contexts.

Initialize with quiet hardware and all clients already barred. Attach
each context; no initial image is assumed. An adapter must prepare a
complete, restorable image before marking it saved. The manager tracks
an all-or-nothing validity bit, not individual register validity. The
hardware/virtualization adapter must validate coverage and readiness.
Bootstrapping an already active physical Windows display requires careful
capture/initialization by the adapter, not an implicit grant.

- IDLE: quiet hardware, no client grant; valid private snapshots available.
- OWNED: exactly one physical client; its saved image is invalidated
  (may already be stale), independent inactive images remain valid.
- SWITCHING: ordinary physical and virtual grants all denied. Only the
  controlled callbacks may access hardware or images.
- FAULT: no owner granted. Hardware state may be unknown; other valid
  independent private images still usable. Explicit reset required before
  issuing another physical grant.
- UNINITIALIZED: no access and no attached contexts.

The manager is not a lock nor a hardware-enforced access barrier.
Serialize the entire transition and each client access, including
validation and actual use under the same synchronization. Do not cache
grant results; asynchronous operations already accepted must be tracked
and drained by quiesce. A callback cannot reenter and mutate the state
machine. This also excludes concurrent virtual writes to an image while
it is saved/restored. The OS adapter must arrange safe scheduling and
interrupt/command completion without deadlocking the VMM. Reentry returns
BUSY, but ordinary C reads/writes in this module are not atomic or an
adequate substitute for serialization. No generation counter is needed
until a concrete asynchronous adapter protocol is defined.

## Handoff sequence

1. Confirm target belongs to manager and has a complete valid snapshot.
   A repeated request for the same owner is a no-op. Invalid or absent
   target does not revoke current owner (NULL deliberately releases).
2. Revoke physical grant; enter SWITCHING, bar ordinary image access.
3. Quiesce old owner: stop cursor/timer producers, finish pending
   acceleration, stop client access, establish a stable capture.
4. Capture old context, including all required state. Only successful
   capture marks saved image valid.
5. Restore incoming image: program the appropriate mappings/registers,
   memory, palette and cursor, invalidate/reconcile hardware caches,
   verify complete readiness. Restore must not modify the saved image
   and must not resume asynchronous work before grant.
6. On success mark incoming image stale and grant the physical device.
   A release omits step 5 and returns to IDLE after successful capture.

No assumed OEM VDD callbacks, speculative hardware accesses or
automatic rollback. A failed operation latches FAULT and leaves no
physical owner. Error return distinguishes the failing phase:

| Failure | Outgoing saved image | Incoming image | Hardware access |
| --- | --- | --- | --- |
| Preflight invalid target | unchanged | unchanged | old grant unchanged |
| Quiesce | invalid | unchanged | all denied |
| Capture (including partial write) | invalid | unchanged | all denied |
| Restore (including partial physical write) | valid if captured | still valid | all denied |
| Reset | unchanged | unchanged | all denied |

Recovery calls the optional hardware reset callback to establish a
known quiet and cache-invalidated physical state. It does NOT recover
data lost during a failed capture. It returns to IDLE, without issuing
a grant; a subsequent normal restore is required. If reset is absent or
fails, remain faulted. A lost image must be reconstructed or discarded
by the adapter explicitly before it can be made valid again. Destroy a
detached inactive context normally; release a physical owner before
destroying it. Faulted invalid contexts may be detached once no callback
is executing; hardware remains blocked by the fault latch.

## Validation

A simulated single-aperture banked device uses the existing
hardware/sim_bank backend, with 2 full 64 KiB banks and a partial
third bank, distinct visible/offscreen storage, fake register/DAC/cursor
state, and a pending asynchronous write. Three independent images
exercise 30 handoffs, including background updates, bank-boundary
access, restored bank selection, preservation of all backing bytes, and
offscreen pending work drained before capture. Checks compare complete
simulated state to a separately maintained expected image, not merely
the currently visible buffer. Tests validate release and lifecycle,
cross-manager/invalid target rejection, same-owner no-op, callback
ordering, and nested requests while revoked. Fault injection covers
failed quiesce, partial capture, partial restore, initial restore,
release capture, reset failure and no reset callback. Valid unaffected
images survive; physical access stays blocked until reset plus restore.

This is a behavioral simulation and tests a policy; it does not prove
real VGA register, plane, bank, latch, DAC or engine save/restore.
Neither native ET4000AX nor S3 physical ownership has changed.

## Next order

- v0202 PALPROBE native Watcom link / Win3.1 Enhanced boot still pending.
  Test separately; no v0203 display driver rebuild or hardware test.
- Develop a physical-state capture/restore interface for baseline VGA
  and ET4000AX extension state from verified hardware facts; establish
  mode-aware register, plane and bank inventory, safe restore order,
  and mock-port/VRAM tests before using real hardware.
- Establish public VMM/VDD/3GR service ABI and how it maps to this policy.
  VM lifecycle, trapping, virtualizing text mode, SIM/DOS validation and
  Windows system-message mode are explicit prerequisites to replacing an
  existing VDD. Begin with exclusive access; do not emulate independent
  CRTC/MemC ownership until there is a demonstrated need.
- Keep the rendering/hardware API stable. A future DRV grant bridge and
  VDD can each use shared abstractions without duplicated chipset forks.
  Defer all OEM S3 acceleration debugging; no VESA dependencies.
