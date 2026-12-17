# v0257 — documented native VDD access route

## Architecture correction

The v0253–v0256 private Win16 LDT aperture/render-lease experiment is
not a Microsoft-required display-driver protocol. Retain its code and
tests as experimental evidence, but do not integrate it into the
production driver. The v0257 direction is the conventional owner-based
VDD: one physical video owner, ordinary protected-mode video access,
private backing for nonowners, explicit ownership change and save/restore.

References (public documentation, no copied driver code):

* Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide, chapter 18
  (VDD, page-fault handling and focus) and section 19.6 (physical memory
  access, including a VDD example mapping physical A0000h for 64 KiB
  during Device_Init):
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
* Ralf Brown's Interrupt List, Win386 VMM services, _PhysIntoV86
  (005Eh) and _MapPhysToLinear (006Ch):
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html

The DDK example is for Win386 3.0; the VMM service identifiers and
earlier Palettium isolated native probes are consistent with the 3.1
route. Actual selected-VDD 3.1 behavior still needs verification.

## Two distinct address spaces

1. The resident selected VDD maps A0000h..AFFFFh once, in Device_Init,
   using _MapPhysToLinear(A0000h,10000h,0). This gives a ring-0 DS
   offset independent of the current VM alias. It is not a VM mapping
   and is never returned to a protected-mode client. The mapping remains
   for the session; shutdown disables use. VGA/ET4K shared plane algorithms
   use byte port I/O and exact byte transfers through this resident bus.
2. For a physical owner's fault in A0h..BFh, _PhysIntoV86 maps that
   physical page at the matching guest page. The current owner may
   retain this mapping until the next ownership transition. Every other
   VM must be denied physical access; the transition revokes mappings
   before touching hardware. Ordinary KERNEL __A000H is not changed.
   The present implementation resolves only physical-owner page faults;
   nonowner fault emulation/backing is not yet connected to this native
   hook.

These are separate mappings, with separate purposes. The ring-0 mapping
is not permission for a VM to access the hardware. In particular, do not
make the VDD's address a Win16 selector or maintain a separate per-DDI
render ENTER/LEAVE handshake.

## Implementation

* palvbus.asm: fixed VMM calls, resident port IN/OUT, byte block transfers,
  one-page identity mapping. C limits access to the installed port list
  and fixed 64 KiB ring-0 aperture.
* pal_vdd_bus.c: reusable PAL_VgaPlaneIo binding for resident operations,
  no arbitrary physical addresses. Use during an existing synchronous
  serialized bootstrap or ownership-switch transaction after revoking
  VM mappings. Begin and end audit the existing fences, with a sticky
  fault on a rejected operation. Port callbacks have no error return;
  successful end is mandatory before owner publication.
* pal_vdd_fence.c and pal_vdd_page_route.c: resolve a physical-owner
  V86 aperture fault using the current VM and actual shared owner state.
  Audit stable roster and all V86 aperture PTEs, including the current
  low alias, before and after mapping. Refuse an already-present fault,
  inconsistent ownership/aliases, foreign physical frames or late
  failures. Dispatcher fails terminally; no optimistic fault return.
  The selected router must bind the context, enforce the existing
  serialized scope and perform native fault disposition. No new
  unconditional affirmative scope callback.

## Limits and next engineering step

No production link, installer, DRV change or SYS.INI change. Host tests
mock VMM and port instructions; the GAS assembler byte audit is not
Watcom OMF validation. The resident bus is available to shared capture/
restore algorithms but the real selected lifecycle/router does not yet
instantiate it. PTE audits do not establish scheduler exclusion, PM
alias reachability, exact board decode, or native TLB semantics.
Nonowner virtual memory route and owner physical port forwarding with
hidden-state tracking remain unconnected. The scratch policy must
account for direct physical guest memory writes; a page mapping alone
cannot track VGA latch state. Do not present the current page resolver
as a finished VDD for arbitrary DOS guests.

Next connect actual resident capture/restore and physical owner port
routing to the existing owner switch/lifecycle. Use the documented VDD
control and public services for focus, save/restore, critical sections
and grabber support. Qualify standard KERNEL video selector and normal
owner mapping in a controlled selected-VDD native test, not a fresh
sequence of private-selector experiments. Test one physical owner
first; no need to duplicate Microsoft's more complex VGA sub-owner
scheme. Keep donor-free driver/resource path unchanged and retain
shared C89 algorithms.
