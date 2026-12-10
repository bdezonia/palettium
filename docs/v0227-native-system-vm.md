# v0227 — independent native system VM qualification

The display driver, resources, VDD/grabber configuration and shared
video-context ABI are unchanged. This release adds an opt-in static
non-display VxD, PALSYSVM.386, alongside the original PALPROBE.386.
Neither is a replacement for the existing VDD.

## Why the system VM is special

The Win3.1 Device_Init notification arrives with the system VM handle
in EBX. Unlike a DOS VM it does not receive Create_VM. A real VDD must
associate its system entry during Device_Init and publish readiness
only when the actual startup video context is qualified. Sys_VM_Init
is a later lifecycle point, not a substitute for Device_Init.

The probe checks this first boundary using only Get_Sys_VM_Handle:
VMM service 0003h, device 0001h, encoded CD 20 03 00 01 00, result
in EBX. Device_Init control number 1 is independently cross-checked
against the later Win9x header; the actual Win3.1 runtime qualification
is still required. No DDK source, binary or private SDK is distributed.

## Probe behavior

The original loader-only PALPROBE remains unchanged. New PALSYSVM has
the same anonymous static DDB form (device ID zero, no APIs, no exported
service table), a distinct eight-character name and separate output.
It performs the following:

1. Save general registers and flags, clear direction flag.
2. For EAX other than Device_Init, return success without a service call.
3. Save incoming EBX on the ring-0 stack; call Get_Sys_VM_Handle.
4. Pass returned EBX and original EBX as two opaque DWORDs to the
   freestanding C89 cdecl checker. Neither is dereferenced.
5. Clear carry for exact nonzero equality; set carry for mismatch.
   Restore original flags (other than CF) and general registers.

Device_Init explicitly supports the carry-set initialization failure
result. In this probe that is safe because there is no installed
callback, mapping, allocation, device API, persistent state, or I/O
permission change to unwind. This is not a test of the real registry
or ownership state machine.

The LE audit is extended only for the new probe mode: exact DDB name,
residency, loader relocation to the control entry, exact control
branch, service ID, argument order, C call opcode, stack cleanup and
both return paths. All nonempty executable objects must be resident.
The rel32 C call displacement/fixup itself is not audited; this is not
a complete executable verifier or proof of segment/stack assumptions.
The C checker has no static data or library access; no DS/ES change is
introduced by our wrapper. The public service's native preservation
and Watcom link/ABI still require runtime testing.

## Hook installation boundary

Public Win3.1 interface descriptions say Install_IO_Handler is called
during Device_Init and reports success/failure via CF. The multi-hook
form supplies the failing port in EDX; the description does NOT promise
atomic rollback of previously registered ports. Hook_V86_Page may
refuse an invalid or already hooked page. A failed hook installation
is therefore not a general-purpose transaction, and the mapping
coordinator cannot treat it as one.

Do not install any video hooks while the OEM VDD is still present.
Before a real independent VDD initializes:

- Preflight all memory, board profile, callback storage, and platform
  capabilities. Initialize the system entry but do not grant access.
- Determine documented removal or loader cleanup behavior for each
  hook, exactly for the target OS. Do not infer a Win95 service
  exists in Win3.1 or that failed initialization removes every hook.
- If rollback cannot be demonstrated, do not return ordinary init
  failure after publishing callbacks that may outlive the driver.
  Establish a supported fatal-init/abort path or keep resident
  handlers and appropriate execution barriers; neither is implemented
  yet. Do not acknowledge an unhandled video instruction as completed.
- Only after all hooks and real trap fences are established may
  the mapping coordinator permit access. Registry state alone is
  not actual VMM I/O or memory protection.

This is a design gate, not a native hook installer. There is no hook
or hardware access in either probe.

## One native qualification (Enhanced only)

From repository root:

    sh windows/win31/vxd/build-probe.sh
    sh windows/win31/vxd/build-sysprobe.sh

Expected: both narrow audits PASS and build/vxd/PALPROBE.386 plus
build/vxd/PALSYSVM.386. If either fails, supply full build output and
do not install a stale artifact.

Snapshot a known-good Enhanced VM, preserve SYSTEM.INI, and keep the
current DRV/VDD/grabber untouched (S3Accel=0 if using S3). Exit Windows.
Copy only PALSYSVM.386 to C:\WINDOWS\SYSTEM and add inside the existing
[386Enh] section:

    device=C:\WINDOWS\SYSTEM\PALSYSVM.386

Rename old BOOTLOG.TXT, start WIN /B, open and close one DOS prompt,
and exit Windows cleanly. Send build output and fresh BOOTLOG.TXT.
Remove the added device line after the test. If startup fails, restore
SYSTEM.INI/revert snapshot; use PALPROBE.386 **instead** of PALSYSVM
for a separate loader-only control if needed. Never install both at
once. No Standard-mode duplicate or DRV rebuild is required.

A successful desktop alone is not proof that the probe loaded.
BOOTLOG must identify the relevant VxD and initialization success
to count as evidence; a log that does not expose it is inconclusive.
Do not infer that unrelated VM notifications were tested simply
because a DOS prompt opened.

## Interface references (facts only)

- Norton, Writing Windows Device Drivers (1992), ch. 7 and Appendix F,
  especially Device_Init, Get_Sys_VM_Handle, Install_IO_Handler,
  Install_Mult_IO_Handlers and Hook_V86_Page:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Thielen, Writing Windows Virtual Device Drivers (1993), ch. 1, CF
  initialization result:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- RBIL, service encoding and ID 0001h ordinal 0003h:
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html
- Later VMM message value cross-check (not a Win3.1 DDK substitute):
  https://github.com/JHRobotics/vmdisp9x/blob/main/vmm.h
