# v0224 — VM lifecycle and handle association

## Design

One OS-neutral C89 `RG_VideoVmRegistry` owns policy for one initialized
exclusive video owner. The platform allocates stable entries, slots and
distinct backing storage; the registry attaches/detaches their slots
and associates a nonzero opaque 32-bit VM handle with each entry.
No fixed VM count, heap dependency, VMM constants or VGA-specific
types enter common code. Lookup is linear in the number of live VMs.
No registry or linked entry may be copied. Calls are serialized with
all producers, callbacks, physical and virtual access.

Native handles may be recycled. Each successful creation receives a
new nonzero generation that does not wrap (creation refuses exhaustion).
Resolve an OS-supplied handle at the actual notification/dispatch
boundary; queue the resulting handle+generation, never the raw handle
alone or a borrowed entry pointer. The reference belongs to one
registry lifetime; queued work must be canceled on registry teardown.
The registry does not validate raw OS memory or interpret VM handles.
The platform must trust its own native event delivery.

| State | Guest access | Physical eligibility | Saved view |
|---|---|---|---|
| Creating | No | No | No |
| Runnable | If private grant | Explicit select and restore | If private grant |
| Suspended | No | No | If saved |
| Stopped | No | No | If saved |

A saved view is immutable presentation data, not a VGA guest memory
read (which would change latches). The gate returns a const slot;
the presentation adapter must honor read-only backing semantics.
The registry does not implement a renderer, grabber or allocator.
If the saved image is lost or invalid, the view is unavailable.

Creation attaches an invalid slot. Board/OS adapter prepares a complete
independent saved image and explicitly publishes it. Only then may
initialization finish. Initial system snapshot/bootstrap capture is
still the platform's responsibility; registry initialization does
not read live hardware. Ready and resume never imply physical grant.
Select is an explicit request, independent of focus and VM scheduling.
Owner callbacks remain responsible for synchronized capture/restore;
all logical grants are denied during transactions. The native
adapter must fence actual hardware apertures/ports and unscheduled
execution until access mappings are consistent. Logical gates alone
are not a hardware protection mechanism.

Suspend and stop revoke execution eligibility before releasing a
current physical owner. If quiesce or capture fails, the requested
state remains suspended/stopped and the owner enters its existing
fault state. A lost snapshot is not resurrected automatically.
Other valid private contexts remain eligible per owner policy.
Stop is idempotent and works on partially created or suspended VMs.
Destroy is separate and requires stopped state, canceled callbacks,
unbound VGA dispatcher, revoked mappings and no physical ownership.
Destroy after a failed capture is permitted once the grant is gone.
System entry is created first and destroyed last; no new DOS entries
after system stop. No automatic owner selection or fault reset.

For all guest events the platform first resolves the token and asks
`rg_video_vm_guest`, then verifies the returned slot is the same
one bound to its `PAL_VgaGuestVm`; only then call the v0223 dispatcher.
Similarly use `rg_video_vm_physical` for live hardware and
`rg_video_vm_view` for presentation. No cached positive permission
across unlock, no direct dispatch bypassing lifecycle. The existing
lower-level APIs remain unchanged for stand-alone DOS tests and
hardware adapters.

## Windows 3.1 ABI research carried forward

The following mapping is a design proposal, not installed callbacks.
Exact native control codes/register preservation and service ordinals
must be checked against the matching SDK/loader before activation.

- Device_Init supplies the System VM handle; it does not receive the
  ordinary Create_VM notification. Create attaches its registry entry.
- Create_VM allocates guest storage and associates its handle;
  VM_Critical_Init is a restricted phase; VM_Init (Sys_VM_Init for
  system VM) completes readiness after qualified snapshot publication.
- Set_Device_Focus identifies focus and possibly a specific device;
  do not assume every focus event means a new physical video owner.
- VM_Suspend revokes execution eligibility; VM_Resume can fail if a
  valid context cannot be prepared. A non-failable suspend notification
  must not pretend to succeed at physical release when the owner faults:
  the eventual native adapter must retain fail-closed mapping policy.
- VM_Terminate is not guaranteed on abnormal exit. VM_Not_Executeable
  stops guest access; Destroy_VM releases the remaining resources, even
  if a preceding creation failed. Retaining a valid final image allows
  a terminated window to remain visible. Exact native failure cleanup
  paths and shutdown ordering must be tested.
- I/O trapping is per VM. Published Install_IO_Handler and Simulate_IO
  contracts include native registers and operation-width flags; atomic
  indexed OUT should not be blindly decomposed. Foreground trapping
  must preserve hidden-state evidence until direct access is qualified.
- V86 page hooks can map memory or handle inaccessible pages, but page
  faults restart instructions unless correctly completed. A VGA plane
  store is not generally a linear CPU-addressable buffer. Unsupported
  memory access needs explicit safe policy, not pass-through.
- Get_System_Time is in milliseconds and cannot be called during
  ring-0 interrupts. This is not sufficient evidence of retrace polling
  progress; native timing and safe callable context must be qualified.
- DDK documents INT 2Fh AX=1684h for the Enhanced grabber's VDD entry
  point. Pair VDD and grabber with a common presentation contract.
  The VDD must satisfy the OS-facing service ABI as well as capture
  and restore hardware. Standard-mode grabber remains a separate adapter.

References (interface research only, no sample code incorporated):
- Norton, Writing Windows Device Drivers (1992), pp. 118–121,
  136, 317, 327, 362–363:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Thielen, Writing Windows Virtual Device Drivers (1993), ch. 3, 6:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Microsoft KB Q75008, per-VM video I/O trapping:
  https://jeffpar.github.io/kbarchive/kb/075/Q75008/
- Windows 3.1 DDK Device Driver Adaptation Guide, services/notifications:
  https://dos-help.soulsphere.org/ddag31qh.hlp/winint2fabout.html
- Windows 3.1 DDK compatibility guidance:
  https://dos-help.soulsphere.org/ddag31qh.hlp/ovr_compat.html

## Validation and next boundary

Strict-C89 focused lifecycle test exercises invalid/duplicate handles,
shared storage/slot refusal, partial create, separate system/guest
lifetime, suspend/resume, retained view, handle reuse, generation
exhaustion, reentrant mutation denial, injected quiesce/capture/restore
failures and fault recovery. Actual VGA mock tests exercise both
qualified profiles with registry gating, private buffered DAC progress,
physical grant and saved terminal image, destroy/rebind, stale token
refusal and no implicit timing rebase. No native executable changed.

Next: Win3.1 I/O adapter converts documented native trap input into
the existing dispatcher and resolves handles through this registry.
Start with a host-tested decode/dispatch boundary and explicit
unconsumed outcomes; do not hook native ports or map pages before
loader and ABI verification. PALPROBE remains an independent loader-only
milestone. No VESA, KEY generalization or proprietary S3 VDD debugging.
