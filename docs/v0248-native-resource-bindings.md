# v0248 — Win386 native resource bindings (compile-only)

The v0245 and v0246 isolated native tests proved basic VMM port delivery
and private V86 page mapping/revocation respectively. v0247 built the
resource-registration policy and explicit candidate VGA/ET4000AX inventory.
This revision connects that policy to fixed Win386 VMM primitives without
creating a loadable VDD, changing any video route, or granting hardware
ownership.

## Loader identity is not version detection

The Windows 3.1 replacement must be the selected display VDD with the
reserved VDD device ID 000Ah and the documented VDD ABI. Microsoft DDK
guidance describes replacing a device using its device ID; conflicting
duplicate IDs are loader errors, not a supported sharing policy. A
SYSTEM.INI spelling, guessed version, or auxiliary VxD declaration
does not establish that the selected device actually owns video.

Windows 95 introduced the documented Get_DDB service (ordinal 0146h).
Do not use it or undocumented DDB-list traversal in Win3.1 code.
The eventual VDD's actual DDB/control entry, loader selection and
verified board/bus/decode constraints must implement the resident
attestation contract. No default affirmative attestation is supplied.
A caller-provided mock is useful only for host tests, not deployment.
The reported VMM version 030Ah gates this particular ABI; it does not
identify Windows editions, or certify WfW 3.11 or Windows 95/98 support.
Other versions fail closed until separately qualified.

## C89 native adapter

pal_vdd_resource_native.[ch] requires zero-initialized resident state
and non-reentrant, serial control notifications from the actual VDD.
Its native operations are internal static callbacks; clients cannot
select arbitrary VMM service IDs or callback addresses.

- Sys_Critical_Init: check exact control/handle, Get_VMM_Version low AX,
  and Get_Sys_VM_Handle EBX. Require equality with notification handle;
  run v0247 preflight and reservation only with attestation.
- Device_Init: repeat both native queries, require same system handle,
  reattest same snapshotted inventory and verify the reservation.
  Install all page hooks, explicitly listed port hooks and immediately
  issue matching global-enable calls. The global-enable service has
  no independent success/readback indicator.
- A failed phase sets a terminal adapter error. The existing resource
  state retains precise progress and failure details. No retry,
  rollback, unhook, untrap or deassignment. The future DDB control
  entry must return startup failure on any zero result.
- Close invalidates the state, not VMM hook ownership. Session teardown
  remains VMM's responsibility.

A successful registered result is not authority to map, execute, access
hardware, publish to the Win16 DRV, or activate a VM. No such operation
exists in this adapter. The callback attestation is a trusted internal
contract, not a security boundary against arbitrary kernel code.

## Assembly ABI

palvressvc.asm defines only seven cdecl primitives in resident _LTEXT.
The actual VDD must supply two external resident callback symbols,
PAL_VDD_PAGE_FAULT and PAL_VDD_IO_TRAP. No stub or callback argument
exists; linking an executable image without these definitions fails.
No DDB or LE link recipe is supplied. The staged OBJ is not installable.

Each wrapper saves flags and all general registers, clears DF, invokes
INT 20h plus the 32-bit service ID, places any result into saved EAX,
and restores registers/flags. Hook shims consume CF immediately.
C-ABI services pass fixed/narrowed argument lists right-to-left and
remove arguments before register restore.

| Service | VMM ordinal | Parameters / result |
| --- | --- | --- |
| Get_VMM_Version | 0000h | AX zero-extended |
| Get_Sys_VM_Handle | 0003h | EBX copied to saved EAX |
| _Get_Device_V86_Pages_Array | 0074h | vm, private nine-DWORD buffer, flags=0; EAX |
| _Assign_Device_V86_Pages | 0072h | A0h, 32, global=0, flags=0; EAX |
| Hook_V86_Page | 0071h | EAX page, ESI fixed resident page callback; CF clear |
| Install_IO_Handler | 0096h | EDX port, ESI fixed resident I/O callback; CF clear |
| Enable_Global_Trapping | 0097h | EDX port, no independent result |

The C adapter verifies the query scope (system/global), exact aperture
range, candidate port membership and immediate matching global-enable
order. On Watcom, the compile-time checks require 32-bit C unsigned
and unsigned long and precisely 36 bytes in the bitmap.

## Validation and next steps

The focused strict C89 test exercises VGA and ET4000AX inventory
snapshots, both init phases and calls, rejected identity, wrong VMM ABI
or system handle, missing attestation, partial page/port failures, and
terminal close/retry. The assembly audit translates only supported
MASM syntax to GNU as, compares complete instruction bytes against
explicit fixtures, and verifies exactly two R_386_32 callback
relocations. This is independent source/byte validation, NOT validation
of Watcom's OMF output, loading, resident LE fixups or live VMM execution.
If GNU binutils are missing, the assembly byte audit reports SKIP.

Native master includes 151 intended jobs, two newly staged objects;
native-list itself does not execute Watcom. The actual toolchain and
driver load remain untested this revision. Do not install these objects
or change SYSTEM.INI; no native experiment required.

Next: establish the actual early VDD init-order and DDB/service contracts,
then define complete callback disposition and scheduling/fencing.
Physical VRAM, PM producer access, text virtualization and 3GR still
need independent end-to-end qualification. Do not use an OEM VDD
workaround or VESA to bypass those prerequisites.

## Sources

Interface references extend those collected in docs/v0247-vdd-resources.md.
- Microsoft DDK 3.0 Virtual Device Adaptation Guide, control messages,
  resources and replacement ID requirements:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Ralf Brown's Interrupt List, device 0001h VMM interface,
  0000h/0003h/0071h/0072h/0074h/0096h/0097h and 0146h:
  https://github.com/cirosantilli/ralf-brown-interrupt-list/blob/master/inter61b/INTERRUP.F
- Microsoft Windows 95 new VxD services documentation: Get_DDB is
  not a Win3.1 interface. Do not rely on an undocumented equivalent.
