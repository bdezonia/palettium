# v0250 — VMM roster, V86 fence and system producer admission

The selected Palettium VDD still needs an actual platform proof of
exclusive display ownership to use shared RG_VideoMap transactions.
v0249's current-VM predicate was intentionally not implemented;
this revision adds concrete observations and a separately qualified
native V86 closure operation. No existing display driver is changed.

## Three separate requirements

1. Scheduler: stable complete actual VMM roster, nonnested context,
   no competing display callbacks, VM execution, or interrupt-driven
   producers. Get_Cur_VM_Handle, Get_VMM_Reenter_Count and
   Get_Next_VM_Handle provide observations, not a lock. The latter
   is a circular list of all VMs, not only runnable ones. Compare
   the exact cycle and membership with the Palettium registry
   before using any native handle, and again after modification.
   Get_Crit_Status_No_Block returns critical-section owner/count
   and a carry indication of a priority boost; it does NOT certify
   exclusion. A Win3.1 VMM critical section can still permit
   time-critical VM switching. Do not confuse it with exclusive
   access, or wait in the display callback for a critical section.
2. V86 fencing: revoke the complete 32 hooked pages of A0000-BFFFF
   for every actual VM, including the system VM, and reassert each
   registered port's local trap. Verify the access bits in each
   actual VM high alias and the current VM low alias. No raw routes
   are established by this code.
3. Protected-mode and other producers: stop admission to the
   cooperating display producer and let its single in-flight
   operation finish; separately exclude direct PM selectors,
   interrupts, nested callbacks and nonparticipants. The gate
   cannot revoke mappings, serialize calls, or control a real
   DRV until the driver and platform explicitly participate.

## Reusable producer

RG_VideoProducer is pure C89, bound once to the system VM's exact
generation. Starts DRAINED, opens only with a verified logical
system physical grant. A platform must separately qualify actual
PM routes and hidden state before opening. Acquire exactly one
lease per entire hardware operation, including cursor, banking,
palette and acceleration completion when applicable. A drain
closes admission immediately; an outstanding operation has to
leave with its exact token and the grant still valid. The caller
defers a transition rather than waiting or forcibly releasing.
Stale tokens are rejected. Lost authority while active and token
exhaustion quarantine the gate. Never reuse a live gate across
system generations. These are cooperating serialized operations
and not an atomic lock or a hardware-authority certificate.

## Staged Win386 native service surface

palvfence.asm provides narrow original wrappers for these VMM
ordinals (VMM device 0001h):

| Ordinal | Operation | Argument/result |
| --- | --- | --- |
| 0001h | Get_Cur_VM_Handle | EBX handle |
| 0006h | Get_VMM_Reenter_Count | ECX count |
| 003Bh | Get_Next_VM_Handle | EBX current / next handle |
| 00F1h | Get_Crit_Status_No_Block | EBX owner, ECX claims, CF priority boost |
| 0060h | _ModifyPageBits | vm,A0h,32,~7,0,PG_HOOKED=7,flags=0 |
| 0061h | _CopyPageTable | linear page,32,private DWORD buffer,flags=0 |
| 0098h | Enable_Local_Trapping | EBX VM, EDX port (no success result) |

Fixed private aperture and buffer size, no general mapping API.
VMCB CB_High_Linear at offset 4 is used only after actual native
roster validation; check alignment, lower bound and overflow before
accessing page-table entries. The zero-handle readback is the
low alias of the current VM, not a global operation. The wrappers
preserve caller registers/flags except scalar return value.
_ModifyPageBits with flags zero also clears accessed/dirty state;
use the existing full capture path, not dirty-page assumptions.
No scheduler mutation, critical section acquisition, priority
changes, VM suspension, port untrapping or raw physical accesses.

The control gate now distinguishes the beginning of the verified
Sys_VM_Init route from the completed system phase. No page
modification at earlier initialization stages. The scope callback
is mandatory and must establish serialization for the WHOLE
attempt; repeatedly sampling the scope and VMM state is diagnostic,
not a way to construct exclusion from racy observations. The actual
scope provider is deliberately unresolved. Native registration
must be live and the cooperating producer drained.

The fence returns detailed expected roster length, attempted and
successful modifies, requested traps, verified VM counts, failing
VM/PTE and low-alias verification. A failed modify may have changed
mappings. Never undo or retry implicitly; keep the system quarantined
and explicitly re-fence under qualified authority. Local trapping
does not return a result, so a request count cannot be called port
bitmap verification. V86_CLOSED reports the observed inaccessible
V86 PTEs and local trap requests only. It is NOT a complete
RG_VideoMapOps.fence, route arm, PM proof, or hardware grant.

## Next integration

Establish actual VMM execution scope and lifecycle scheduling
rather than claim blanket exclusion from current-VM/critical-state
queries. Define a private protected-mode producer protocol for
Palettium's DRV and match it to actual selector/port access and
whole-operation boundaries. Handle startup and newly created VMs
before they run. Independent page resolver, physical scalar I/O
policy, guest stop/deferral, bootstrap and lifecycle router remain
unresolved. Use the shared VGA/ET4K path with hardware-specific
work only for true differences. No OEM S3 acceleration work or VESA.

## References (interface facts only)

- Windows 3.1 DDK Virtual Device Adaptation Guide help:
  https://dos-help.soulsphere.org/vdag31qh.hlp/Begin_Critical_Section.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Get_Crit_Status_No_Block.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Get_Cur_VM_Handle.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Get_VMM_Reenter_Count.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Get_Next_VM_Handle.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Enable_Local_Trapping.html
- Windows 3.0 DDK service argument/flag documentation, cross-checked
  with period Win3.1 references:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Thielen/Woodruff, Writing Windows Virtual Device Drivers (1993):
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Ralf Brown Interrupt List, VMM ordinals:
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html

No vendor implementation source is incorporated. Host tests use
real Palettium registry/map/model and mock VMM observations and
operations. GNU as validates translated instruction bytes, not
Watcom OMF or live Win386 behavior. No installable VDD or test in
SYSTEM.INI is supplied this milestone.

Full regression: make test-all exit 0, 351 PASS lines. Native
master plan 157 jobs (no tools invoked). GCC freestanding 32-bit
syntax/critical-layout assertion with minimal limits.h succeeds.
