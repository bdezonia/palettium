# v0252 — deferred display selection and Win386 global events

Continue v0251. The new code is original, staged, C89 where
possible, and independent of the graphics chipset. No loader,
public VDD services, production DRV build, or hardware-specific
workaround added.

## Findings and architectural decision

Period Win386 references distinguish three separate things:
execution focus (what will run), device focus (which VM the
device should serve), and actual exclusive hardware access.
Set_Device_Focus (control 0Fh) supplies target EBX and device ID
EDX (0 = all devices, 000Ah = VDD); target need not be current.
The 3.0 DDK explicitly describes VDD restoration as deferred
event work, and the 1992 Win3.x reference corroborates native
focus arguments. Other devices' focus calls are ignored by the
new VDD focus branch, not treated as display ownership changes.

**Correction to earlier handoffs:** VMM Suspend_VM cannot
suspend the system VM (nor a critical-section owner), and actual
VM_Suspend is not vetoable. The Win16 system producer may be
descheduled and must get a chance to complete its lease before
a voluntary display transition. Do NOT implement blanket
Suspend_VM/Resume_VM as an exclusion lock. For received mandatory
VM_Suspend, VM_Not_Executable, Destroy_VM, system termination
and message-mode notifications, the real router must perform
the required lifecycle policy synchronously or quarantine/fail
closed; cannot use the voluntary focus queue to acknowledge an
unperformed stop. A non-owner guest can eventually be retired
with independent per-VM route closure; do not touch active system
hardware just to deliver that guest notification. That lifecycle
implementation remains separate. No new scheduler mutation,
priority boost, critical section claim, semaphore, timeout or
forced takeover. In particular we do not copy the legacy driver
critical-section timeout/reinitialization behavior.

## Portable transition coordinator

RG_VideoTransition binds once to the existing RG_VideoMap and
RG_VideoProducer (exact system generation). Only a **voluntary
display selection** (one latest target, or explicit idle) is
queued. Copy exact handle/generation, not VM pointer. Invalid
request leaves earlier portable selection intact; the native
non-failable focus branch escalates an invalid relevant focus
notification to terminal failure rather than lying to VMM.

1. On requested selection, close producer admission immediately.
   If an operation is active, phase DRAIN, no event, no hardware
   or mapping operation. The current map remains the previous
   coherent mapping; platform must qualify its safety during
   deferral. Never force-release a lease.
2. When the producer leaves, observe transition PENDING (fully
   drained); schedule a single event. Multiple subsequent focus
   requests replace the desired selection while sharing the
   same outstanding event. No spin/poll loop. No transition
   execution from a PM call or focus notification.
3. On actual event delivery with a real exclusive nonblocking
   scope, revalidate exact target (runnable and eligible).
   Run existing RG_VideoMap transaction: fence, capture former
   owner, restore desired owner, arm coherent trapped routes.
   Null target releases ownership. A retired/recycled generation
   cannot accidentally become the new grant. No implicit fallback.
4. Verify actual post-map route/scope policy with a mandatory
   independent callback, including a no-op same-owner selection.
   Open cooperating system producer only on the exact physical
   system grant and complete native-route qualification. Keep
   admission drained on a guest or idle grant. No guest resume.
5. Failed fence/restore/arm, verification, event delivery or
   scheduling is terminal for this bring-up coordinator. Preserve
   uncertain lease; no implicit map rollback or recovery, never
   publish normal execution from terminal state. A map may still
   appear READY (last coherent logical state) after a coordinator
   fault; actual router must withhold dispatch/resume and stop
   normal execution. A qualified shutdown closes/cancels without
   changing hardware or attempting a fallback selection.

The coordinator is not a mutex or a source of hardware authority.
All state/registry/map/producer operations are serialized in the
actual registered VDD domain. No dynamic allocation or per-pixel
operation at the transition boundary.

## Concrete native event mechanism

Windows 3.x Schedule_Global_Event (VMM ordinal 000Eh) queues a
resident callback for the VMM's return-to-VM path. It is not
target-VM-specific, and unlike Call_Global_Event we do not use
the form capable of executing inline. Input ESI=callback linear
address, EDX=reference data, result ESI=event handle. Native
callback arrives with EBX=current VM, EDX=reference data,
EBP=client frame. We ignore the client frame. Cancel_Global_Event
(0012h) takes ESI handle only; a consumed event must not be canceled.
These ordinals and calling conventions are verified using the
period reference and RBIL. No arbitrary callbacks or client
addresses are accepted. Two services and one fixed callback in
palvswitch.asm, original assembly.

PAL_Win31VddSwitch owns native ticket and handle separately.
Tickets are nonzero monotonically increasing DWORDs; wrap refusal.
Opaque event handles retained only until consumed/canceled; stale
ticket/duplicate deliveries ignored without referencing a target.
On valid delivery clear the outstanding handle before applying.
On close mark closed/clear first, cancel once if outstanding
under serialized scope; never cancel a consumed handle. Unexpected
inline/reentrant event is terminal rather than attempting a
transaction from inside the scheduling service.

Actual native PM dispatcher must associate the same transition
object with producer, map and control. The v0251 exact LEAVE now
calls the event wakeup path after successful token release and
before returning a successful reply. It does not execute the
event inline. In the native path a missing association or
terminal event-scheduling failure is a separate return disposition,
not a valid wire reply. palvpm.asm consumed=1, not-recognized=0,
terminal!=0/1; terminal takes the documented nonreturning
Fatal_Error_Handler. The event callback has the same bring-up
fatal path for unqualified/failed work. Actual stop/recovery policy
is still required before production; do not treat fatal as the
normal DOS-switch implementation. Test-only lower-level PM C
dispatcher can be used independently without a switch association.

Actual router passes only real relevant Set_Device_Focus
notifications to the focus branch. It must ensure deferral is
admissible (e.g. message-mode and shutdown transitions need
their own rules). A positive result is queue acceptance ONLY,
not physical owner publication. Native callback current handle
can be different from target. The VMM return path is a useful
place to run the work but not an exclusive lock by itself:
event origin, actual current handle, nonnested observation,
live registration, and **mandatory external scope** qualify
all competing producers (including IRQ, PM and nesting). FOCUS/
RELEASE scope must verify prior route safety until event;
EVENT scope stable across the whole nonblocking map transaction;
CLOSE scope serializes cancellation. No affirmative proof or
actual selected router/context supplied. Do not assume VMM
dispatch automatically excludes an IRQ touching video, and never
disable interrupts for a full VRAM transfer.

## Protected-mode route direction

The existing Win16 adapter in pal_et4k_win16.c reads/writes the
aperture through PAL_Win16Video.aperture_selector; the current
startup resolves KERNEL's global __A000H. This is a shared
selector, not our allocation. Do not rewrite its descriptor or
claim exclusive ownership of it. The independent driver build
can instead receive a qualified private selector through the
already-existing aperture_selector field, shared by all banked
and planar hardware backends. No per-chipset workaround.

Research establishes an important limit: _ModifyPageBits applies
to the VM's V86 range, not arbitrary global PM mappings. The
_MapPhysToLinear service returns a session-lifetime mapping of
physical memory; simply giving a ring-3 selector to it is NOT
a revocable PM route. Keep a qualified ring-0 physical-access
route separate from any PM driver alias. Investigate the
VM-specific _Allocate_LDT_Selector and descriptor query/update
interfaces for a driver-owned 64 KiB aperture selector; verify
native descriptor, effective page mappings/protection, ownership
of every alias and actual loaded-selector/cache behavior before
using descriptor invalidation as a fence. A nonpresent descriptor
alone does not necessarily revoke a previously loaded cached
segment. No need to alter the renderer or per-bank code. Avoid
providing a permanent unqualified physical alias to the DRV or
treating an arbitrary PM address as in the V86 aperture. Native
port trapping and V86 readback also do not prove PM port/alias
closure. The actual mapping implementation is not yet supplied.

## Host and native qualification

Tests exercise the actual VGA and ET4000AX models, registry,
producer and map, real private PM C loopback, new focus/leave
event adapter and real v0250 V86 fence policy (mock VMM
operations and separately mocked PM qualification). A focus
switch while lease active performs no physical I/O, then the
matching LEAVE schedules one event, still no physical I/O.
Actual callback drives modeled hardware capture/restore; return
to system opens admission again. Further tests coalesce, refuse
wrong device, ignore stale/ticket duplicate, target retires,
same-owner route verification, cancellation exactly once,
reentry/schedule/scope/route failure and ticket exhaustion.
GNU as exact bytes for fixed callbacks, VMM ordinals and
relocations; native master plan 166 jobs (listing/mock tool
orchestration only). No live Watcom or Windows execution, no
installable binary, no SYSTEM.INI edits.

Next: implement qualified **native PM route** verification and
ownership of the driver aperture selector, real nonblocking
physical/page/I/O routes, combined exclusive scope and lifecycle
router. Then hook a wholly cooperating independent DRV build at
outer operation boundaries. Keep prior production drivers and
native baselines untouched. No OEM S3 or VESA.

## Interface references (facts only)

- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide,
  chapters 17.4.2, 18.2, 19, 24 and 26:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Norton, Writing Windows Device Drivers (1992), pp. 121,
  135, 335-337, 349 and related appendix:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Thielen/Woodruff, Writing Windows Virtual Device Drivers
  (1993), chapter 2 (system VM scheduling), chapter 3 (selectors):
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- RBIL VMM ordinal list:
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html

No vendor implementation code incorporated.

Final bookkeeping refinement: actual VMM delivery consumes the
matching handle even if the stronger hardware scope proof fails.
Trusted entry bookkeeping must already be serialized (no IRQ
caller); this does not allow registry/map mutations without
board-scope proof. Latch terminal scheduler failure, do not
cancel an already consumed handle. Full host suite 357 PASS
lines before this final refinement; focused video-registers
suite rerun on final sources passed, including this path.
