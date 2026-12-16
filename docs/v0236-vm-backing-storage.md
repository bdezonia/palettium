# v0236 — real private video backing; native allocation boundary

## Close the native lifecycle milestone

The user's OBS5.TXT is preserved verbatim in
handoff/evidence/v0235-native-OBS5.TXT. It is an actual v0235 native
protocol reply, 24 coherent banks, epoch 28, flags 7:
- Two created and initialized guests, one stopped and destroyed.
- One normal termination, one surviving registered guest.
- Survivor handle 80800000, generation 3, last generation 3.
- 6 suspends, 7 resumes; zero missed/refused/unexpected hardware.
- Exactly three notices: VM_Resume at attached stage for generations
  2 and 3, VM_Suspend at terminating stage for generation 2.
- PASS: CURRENT GUEST REGISTRY.

The notices explain the previous three strict scheduling refusals.
These are native lifecycle scheduling notifications, not permission to
run a virtual video context. Existing PALOBS has no video grants.
No more observer-only lifecycle tests are required for this milestone.

## Shared storage lifetime

A VM needs an independent complete video context, not just its handle
or a placeholder pointer. A VGA image contains registers, access
phase, latches, extension state and an exact private plane store.
Only the plane store is large: 256 KiB for IBM VGA, 1 MiB for the
qualified ET4000AX configuration. Metadata and extension state are
stable caller-owned objects. No common-layer flat pointer arithmetic,
page-size dependency or hard guest count.

```text
platform per-VM record
  RG_VideoVm + RG_VideoContext (registry)
    slot.storage -> PAL_VgaContextImage
      regs/access/latches/extra (board)
      store -> RG_VideoStore (exact private backing)
  PAL_VgaGuestVm (optional dispatcher)
  RG_VideoStoreAllocator (provider)
    Win386 page block -> opaque handle + flat CPU address
```

New include/rg_video_alloc.h defines lease acquisition/retirement.
New vga_vm_storage layer composes existing VM, context and guest
modules. It is shared by base VGA and extended bindings, not by
duplicating VM management for each graphics chip. Create allocates
the exact board capacity and attaches an INVALID image. A structural
publication gate checks the actual binding/store/extension identity,
registers, latches, access shadow and scratch range. Its caller must
already have prepared a complete qualified snapshot: it is not a
snapshot constructor or proof of board-specific capture fidelity.
Native init and explicit registry readiness follow; neither
publication nor readiness grants physical access. There is no
initial blank-memory-is-valid shortcut.

Before destroy, use appropriate registry/map stop and revoke actual
routes/mappings, dispatch and asynchronous producers. The embedded
guest must have been unbound. Detach exact matching generation
before releasing backing. Failed registry destroy leaves allocation
untouched. Failed acquire cleanup/free retains the detached record
in PENDING; retry acts on its original lease, never a reused VM handle.
Detached pending records are not registry members and cannot be
reused or destroyed by handle. Keep metadata/extra/provider live until
release succeeds. The allocator must supply independent backing;
board caller must supply independent per-image extension objects.
No callbacks, traps, hardware ownership or synchronization are added.

## Win386 private page provider

New pal_vmm_alloc implements the flat Win386 adapter using injected
page-service callbacks. The system-memory provider is responsible for
private fixed zero-initialized resident pages; the C adapter keeps
the allocation handle distinct from the flat address. Exact 4096-byte
multiples; 64 pages IBM, 256 pages 1MiB ET. Chunked bounded CPU
copies support offsets above 64KiB and reject overrun, zero-sized and
oversized requests. If the allocator supplies a handle but no usable
address, the lease must be retired even though no valid store exists.
Free failure preserves the lease for retry. Allocation/retirement
are serialized outside access/IRQ callbacks. No physical contiguity,
identity mapping, V86 page mapping, or video I/O is required by this
contract.

Initially plan fixed resident system pages for the diagnostic, not a
permanent memory policy: 64/256 pages per VM plus metadata add up
on period hardware. Fail cleanly when resources are unavailable.
Investigate pageable backing/locking separately when the real callback
scheduling and memory-access constraints are qualified. Keep provider
and storage APIs independent of these Win386 policies.

Native service calling convention and LE integration are deliberately
NOT implemented here. Next increment: verify Win3.1 DDK VMM
_PageAllocate/_PageFree ABI, implement a tiny isolated native bridge
and test allocate/read/write/full retire using the proven observer
transport. Include simultaneous blocks, fail-safe cleanup, distinguish
handle and address, and verify sizes/large-offset independence. Do not
register real video as runnable merely because allocation succeeds.
Do not replace the stock/OEM VDD, install traps or touch hardware for
the allocation probe. Only after allocation and initial snapshot
policy are established should we qualify actual video ownership and
physical/virtual mapping transitions. Initial real system context
capture needs exclusive physical authority and a known access shadow
and scratch; no snapshot against an active OEM VDD. Native snapshot
construction and grabber presentation remain separate milestones.

Native PALOBS v0235 stays unchanged. Display drivers, configuration,
installation, and original resource work unchanged. No S3 OEM
acceleration debugging, VESA or vendor-specific private protocol.

## Validation

```sh
make -f makefiles/Makefile.vgavmstorage test
make -f makefiles/Makefile test-all
```

Tests use actual malloc-backed independent private stores behind the
page-service seam, a synthetic complete image for publication checks,
and aborting hardware callbacks. They cover IBM/extended capacities,
cross-64KiB access, bounds, incomplete image and binding rejection,
separate readiness/ownership, bind/unbind and system-last teardown,
allocation/refusal rollback, malformed service outputs, failed-free
quarantine and retry, handle reuse and stale generations. No native
page-allocation or hardware claim follows from these tests.

Full host regression exit 0, 304 PASS lines. Focused ASan/UBSan
passed with LSan disabled because it cannot run under ptrace;
the host test checks actual release and no remaining simulated
backing allocations. See handoff/evidence/v0236-host-storage.log
and v0236-host-test-all.log.
