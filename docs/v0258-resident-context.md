# v0258 — retire abandoned private aperture protocol, connect resident context

The v0257 documented architecture is now the only active Win386 VDD
direction. The historical releases retain the retired experiment.
Twenty-five files were deleted: private LDT aperture, custom PM protocol,
Win16 selector probe/client, rendering interval and their specialized
tests/build recipes. The DDB's *public* PM API relocation is retained;
it must eventually implement the documented public VDD interface,
not the deleted private protocol. Removed system-only aperture audit
branch; generic foreground owner demand-page mapping remains.

The shared producer, registry, owner, transition, backing storage,
resource registration, native V86 fence, page mapper and deferred VMM
focus event are retained. Focus now schedules a single deferred event
directly from the already drained state, without the obsolete
per-render LEAVE notification. A non-drained producer is refused, not
silently bypassed; actual Win386 synchronization remains to be wired.

## Resident capture/restore

pal_vdd_context implements RG_VideoOps over the stable v0257 ring-0
bus and the existing PAL_VgaContextIo binding. It accepts ordinary
PAL_VgaContextImage storage (the existing VM storage type embeds it).
The same C89 implementation handles VGA and ET4000; chipset extension
operations and key policy remain in the board binding. No VGA or ET4K
register sequences duplicated. Each quiesce/capture/restore operation
begins and ends the audited, fenced resident bus transaction; checked
end is mandatory before success can reach the owner manager.

The startup capture callback is permitted only during Sys_VM_Init and
the existing owner SWITCHING phase. It performs the read-only initial
VRAM capture and explicit replay through the normal restore path.
Ordinary capture preserves known hidden state using the existing
scratch and access policy; after capture the live shadow is invalidated
until successful restore. Unknown scratch refuses capture and leaves
the owner/map faulted, no target grant. This cannot magically recover
unobserved physical memory writes: the selected owner port/memory
route must maintain or invalidate live state; do not treat successful
restore as proof that the shadow remains accurate while clients run.

Host fixture uses actual shared initial bootstrap, owner map,
resident context callbacks, bus callbacks, banked plane transfer
code and deferred focus scheduler. VMM and byte I/O are simulated;
the fixture uses a same-device saved guest, not a complete guest
lifecycle. It tests system-only boot followed by first guest creation,
both ownership directions, coalescing, stale events and scope faults,
full VRAM comparisons, unknown scratch failure. No native board or
Win386 scheduler proof asserted.

The production selected control/router, physical owner port path and
guest fault handling remain unfinished. Next connect real port routing
and hidden state policy, then public lifecycle/services and native build.
No alteration to the current driver, donor-free build, VESA policy
or S3 deferral. No user runtime test at this intermediate checkpoint.

## Applying this overlay

Extract v0258 over the root of v0257 and run:
    python3 tools/prune_v0258.py
This removes only the 25 exact old files (each checked against v0257
SHA-256); if a local file was changed, the script refuses all deletions.
The prune is idempotent; resolve any local differences rather than
force deleting them. A ZIP or tar overlay alone cannot convey deletes.
