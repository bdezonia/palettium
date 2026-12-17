# v0249 — independent Win386 DDB/control/callback boundary

Build on v0245/246 actual isolated VMM mechanism results and
v0247/248 registration policy and native service shims. All new code
original and compile-only; no MS VGA.DRV, VDD sample code, or resources
incorporated. No configuration or production driver changes.

## A staged real descriptor, not a probe

palvddentry.asm defines the 56-byte Windows 3.1 DDB, with SDK 030Ah,
required device ID 000Ah, name VDD padded to eight bytes, original
control entry, and a resident table of fourteen service relocations
in the exact v0247 ordinal order. No default service implementation,
copy of another driver, or fake version return. The device's own
DDB version bytes are a candidate 1.0 and not the VDD_Get_Version
service ABI. V86 API and PM API slots deliberately point to unresolved
symbols: whether both are needed and their exact contracts must be
confirmed before the actual link. Do not substitute nulls or fake APIs
without checking client expectations.

The fixed initialization order candidate 28000000h is consistent with
the later published VMM header lineage. The exact number in the
Windows 3.1 DDK has NOT yet been independently verified; do not claim
qualification from the later header or use it to authorize hardware.
Microsoft KB Q74472 confirms that critical-init of all devices precedes
any Device_Init calls, regardless of order. The real selected DDB,
loader identity and board decode attestation remain essential.

Layout: next pointer 00h, SDK/device words 04h/06h, device version
08h/09h, flags 0Ah, name 0Ch, order 14h, control 18h, V86/PM API
1Ch/20h, loader-produced CS:IP fields 24h/28h, reference data 2Ch,
service table 30h, count 34h. DDB and table stay resident _LDATA/CODE.
Entry thunks in _LTEXT. LE header ID/SDK, export, relocation and locked
object layout still need Watcom/LE qualification. No link script
supplied; native-all may only assemble this OBJ.

## Native entry and control

Control entry saves all general registers and flags, clears DF, passes
the saved register envelope by pointer (cdecl), and restores registers
before returning. Control EAX return convention is private to the
bridge: 0 = success/CF clear, 1 = documented veto/CF set, every other
value = fatal. Saved EBP is not automatically a client structure; the
original router receives all native parameters, not guessed ones.
No register output other than CF is implemented by this control entry;
any control requiring a different output must be qualified separately.

pal_vdd_entry.[ch] connects actual v0248 resource logic to the new
control bridge in a zero-initialized resident context:
- Sys_Critical_Init: native version, actual system, attestation,
  reserve complete aperture (as in v0248); then platform route.
- Device_Init: same system, verify reserved resources, install
  hooks; then platform route.
- Init_Complete: exact previous stage/handle, registered state;
  platform must check complete prerequisites.
- Sys_VM_Init: exact checked stage/handle and registered state;
  actual platform must perform the first-system bootstrap and
  all required checks. Only after its success mark startup stage SYSTEM.
- Other notifications are delivered to the platform router unchanged.
  The actual router must implement lifecycle, focus, message mode,
  PM applications, service client and power/reboot handling as needed;
  only documented vetoable notifications may return VETO.
- A failed/out-of-order/reentrant startup is terminal, closes native
  registration (retaining exact partial counts) and denies retry.
  Early veto for the three initialization phases; incomplete Sys_VM_Init
  or unsupported disposition is fatal. System termination/exit closes
  registration and forwards cleanup, including after startup failure.

The real router and all native context definitions remain future
resident-platform responsibilities. No affirmative default. Ordered
startup is not itself proof of producer fencing, route readiness or
hardware ownership. The platform must not initiate VM video access in
early phases unless its callback routes are actually qualified; the
present bridge provides no early boot physical access. A host model
can supply mock platform operations; production may not.

## Page-fault != I/O completion

Windows 3.1 DDK help Hook_V86_Page specifies EAX page number and EBX
current VM. EBP is NOT the client register pointer. It also explicitly
warns against using CR2. Returning normally causes instruction retry;
a classification (e.g. NEEDS_DECODE) cannot itself resolve the fault.
The page entry requires a real external pal_vdd_page_resolve_native
which returns exactly 1 only after verified resolution. The existing
pal_win31_page_fault classifier and byte service remain reusable,
but no native decoder, raw aperture map or fake null-map has been
introduced. In particular a decoded guest byte alone does not prove
the instruction has completed. A page-hook must resolve the native
fault with a valid mapping or terminate; anything else cannot simply
return. Mapping linear storage still must account for VGA latches
and register-driven address translations.

The I/O trap saves the native registers/flags, passes the address of
the saved EAX slot and EBX/ECX/EDX scalars to the C89 dispatcher;
does not dereference EBP or mutate a client register frame.
The private completion adapter requires:
  - valid scalar width/syntax (byte IN/OUT, atomic word OUT only);
  - explicit current serialized callback/producer proof;
  - live registered native context and READY mapping coordinator;
  - exact system identity in the live registry;
  - registered candidate port (both component addresses for word);
  - exact lifetime/binding and actual HANDLED shared I/O dispatch.
On byte IN replace only saved AL; on OUT preserve saved EAX.
All non-HANDLED results leave the accumulator unchanged, and are
not normal native callback returns. No physical I/O, Simulate_IO,
or partial string/word splitting. The normal private dispatch may
invalidate a damaged image; it must not report a consumed operation.

Both page and I/O thunks allow normal return only for exact value 1.
Otherwise the bring-up failure branch invokes documented
Fatal_Error_Handler VMM 00BEh with EAX=ESI=0. This is explicitly
whole-session termination, not a usable per-VM refusal policy.
The DDK identifies it as non-returning. Even an unexpected return
does not fall through to normal callback completion.
Do not install this implementation with a workload. A verified
per-VM stop/deferral path and qualified physical path are outstanding;
normal applications must not cause whole-session exit merely because
they use a valid but not-yet-supported video operation.

## Validation and actual next integration

- Native master: two more staged objects, 153 jobs. Actual Watcom
  not available here; no native runtime executed.
- Independent GNU as translation checks exact DDB size/fields,
  service ordinals against C enum, all 18 DDB/table relocations,
  3 C entry call relocations, and complete instruction bytes/branch
  displacements. This is not the Watcom OMF or LE audit.
- Real VGA and ET4K host register/plane fixtures exercise real v0248
  registration with mock VMM, ordered startup, terminal early veto,
  fatal Sys_VM_Init failure, lifecycle routing and closure, real private
  port handling and rejection without physical I/O. No platform proof
  is provided by these mocks or the fixture's default zero context.

Next: qualify VDD init order and implement VMM scheduler/current VM
serialization and PM producer fencing, including native resource
ownership; resolve page fault and physical I/O policies; then wire
system bootstrap and real VM lifecycle to the control router. Complete
required VDD service and matched 3GR contracts before replacement
driver tests. No new runtime probe, no VESA, no OEM S3 work.

## Sources (interface facts only)

- Microsoft Windows 3.1 DDK Virtual Device Adaptation Guide help:
  https://dos-help.soulsphere.org/vdag31qh.hlp/Hook_V86_Page.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Install_IO_Handler.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Device_Init.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Init_Complete.html
  https://dos-help.soulsphere.org/vdag31qh.hlp/Fatal_Error_Handler.html
- Microsoft KB Q74472: initialization phases:
  https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/74472
- Thielen/Woodruff 1993, p. 99 DDB:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Ralf Brown Interrupt List VMM service table (00BEh):
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html
- Later header corroboration only (candidate VDD_Init_Order):
  https://github.com/JHRobotics/vmdisp9x/blob/main/vmm.h
- DDB file format cross-check:
  https://fileformats.org/code/program/386/

Full regression evidence: make test-all exit 0, 348 PASS lines.
GCC freestanding 32-bit frame size/offset assertions pass using a
minimal limits.h stand-in (no 32-bit libc headers here). These
checks do not replace Watcom and live VMM qualification.
