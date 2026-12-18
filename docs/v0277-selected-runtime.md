# v0277 — selected VDD startup and page-hook composition

## Milestone

Connect the previously independent control, physical mapping, image capture,
native client, port dispatch and page-fault components into a shared resident
startup and routing composition. This is a host-qualified integration milestone,
not a complete installable VDD.

* The resource lifecycle now reserves the global VGA aperture in Sys_Critical_Init before
  depending on a system VM handle or local trap bitmap. The early identity
  attestation gets VM zero, and must attest the global claim. Device_Init checks
  the Win3.1 VMM version, actual system handle, global and inherited system claim
  before hook installation. The isolated PALRET startup observations at v0271/72
  are the basis for the early/late split.
* The resident runtime bind joins the real control entry and native resource/bus
  services to a supplied actual board binding, page allocation, owner, registry,
  producer, fence and context. Sys_VM_Init performs the fenced initial system
  image capture and restore, route audit/arm, then publishes the page router,
  port dispatch and deferred switcher. No successful publication without each
  required independent platform proof. Boot/arm failure is terminal; uncertain
  resident allocations remain leased rather than freed underneath VMM.
* The page-hook C dispatcher now selects DIRECT, owner MEDIATE or private V86
  completion. The latter two routes require explicit native client services,
  per-reference proof and guest lookup. Current-VM identity, registration,
  fence, producer and generation are checked during retirement. RF is refused,
  and uncertain or attempted consumed events quarantine the map/bus; only a
  proven direct map or retired native instruction reports success.
* A reusable selected VDD native client adapter reads the same VMCB client
  pointers previously qualified in the isolated retirement probe and uses a
  separately audited CopyPageTable shim. It does not use the D000 probe
  mailbox or require a new UMB reservation.

## What the host tests establish

Actual control entry -> early global reservation -> late resource installation
-> resident system allocation and capture/replay -> map/producer audit -> bound
I/O and page callbacks. Both IBM VGA and ET4000AX model instances exercise
this sequence, including refusal of missing startup authority and route proof.
The hook router tests direct mapping, physical mediated byte and private byte
read/write, exact native frame publication, RF/scope refusal, and quarantine
on failure after consumption. Existing staged tests remain regression coverage.
The shared composition is independent of the chipset-specific realization of
the physical context I/O and owner map.

## Native work remaining before deployment

There is deliberately no dummy selected global DDB composition, affirmative
proof callback or invented VDD public API. The actual board binding and native
startup ownership/PM alias/scheduler/debug scope proofs still need selection
and qualification. Implement the Win3.1 VDD public service contract and the
PM/V86 entry and exit routes, including VM lifecycle (BIOS text seed, destroy,
message mode and shutdown) and a safe terminal fault disposition. Link the
selected native LE device with the real resident objects and audit its service
table, imports, layout and entry points. Then test first system boot in a
disposable Win3.1 enhanced-mode VM, before testing DOS window/fullscreen and
VM switching. Unsupported instructions are not silently claimed.

The actual isolated v0272 PALRET PASS is still the native retirement evidence;
the current tests do not establish the selected VDD's behavior inside Windows.
No new diagnostic UMB or repeat PALRET run is requested.
