# v0247 — replacement VDD startup resource boundary

## Accepted native v0246 evidence

Verbatim MAPA, MAPB and MAPB2 reports are preserved in handoff/evidence.
All report exact v0246 signature, flags 0007, segment 1000h.
Guest generations 1 and 2 both match all 4096 bytes. After A closes,
B remains generation 2 with matching data and revoked=1 freed=1.
This qualifies the actual native V86 private map/PTE comparison,
NUL remap and release path under this configuration. Combined
with v0245 (real port callback), the required *basic mechanisms*
are no longer purely host abstractions. No more repeats of these
probes are requested. Remove PALMAP and other auxiliary PAL VxDs
from the normal configuration.

No conclusion yet about arbitrary VGA apertures, physical mapping,
fault instruction completion, protected-mode access or scheduling.

## Acquire resources as the real VDD, not a second device

The 3.0 DDK recommends early resource reservation in Sys_Critical_Init,
with I/O trapping and the rest of initialization in Device_Init.
Microsoft KB Q75004 describes early resource acquisition in the
3.0 VDD; the Win3.1 period book describes the later service list.
Startup sequencing matters because another VxD may reserve these
V86 ranges first. The exact Win3.1 reserved init-order constant and
loader DDB validation are still to be independently established.

_Get_Device_V86_Pages_Array (VMM 0074h) uses the 32-bit C ABI,
(vmHandle, buffer, flags=0). Nine DWORDs / 36 bytes for pages
0..10Fh; bits set mean already assigned. A0..BF is exactly DWORD
index 5, covering the 128 KiB conventional VGA aperture including
both mono and color text. Query global and actual system VM before
assigning. The 3.0 DDK says the global array does not necessarily
include other local reservations, while Norton (3.1) describes a
global query as a combined availability view. Do not infer free
from a global bitmap alone: during first-system-only initialization
also check the system array, then check the actual assignment result.
Do not use this design after guest VMs exist.

_Assign_Device_V86_Pages (0072h) takes a **page number**, count,
VM handle (0 global) and flags=0. Global A0h,32,0,0 once; verify
nonzero result and exact fresh global readback. This allocates no
private storage and changes no physical mapping. The page bookkeeping
is cooperative: even a successful assignment is not a hardware fence
or proof that another kernel driver cannot access physical memory.
Do not claim pages already assigned or reuse an incumbent's hooks.

Hook_V86_Page (0071h) is register ABI EAX page, ESI callback,
carry clear on success. Register each page at Device_Init. Future
actual fault callback must have a complete instruction/mapping or
suspend policy; a callback returning success with no resolution
would simply re-fault. Never install a placeholder.

Install_IO_Handler (0096h) is Device_Init only, EDX port, ESI
callback, carry clear on successful exclusive per-port registration.
Enable_Global_Trapping (0097h) does not return independent evidence.
v0245 verified actual callback for one synthetic port only. Future
per-VM enable, route/readback and producer fencing still required.

Before doing any of this, native adapter must prove the selected
resident DDB is the sole display VDD, its required interfaces are
available, and the actual board/bus decode inventory is qualified.
Not a filename check, boolean from configuration, or a fabricated
VDD version. Win31 service slots cannot be filled with success stubs.
The present identity callback is a **contract**, not native
attestation; only host mocks implement it. Do not link or load
this gate with PALPORT, PALMAP or an incumbent OEM VDD.

## New C89 architecture

vga_resource_ports.[ch] enumerates explicit conventional VGA
ports (20), sorted unique bounded list, no physical I/O. It covers
both conventional CRTC/status pairs, the attribute, sequencer,
graphics, misc, DAC, feature and VGA enable registers. It does
not reserve the entire 3Bx/3Dx ranges: 3BC-3BE may be parallel-port
resources. et4k_resource_ports.[ch] reuses the common inventory
and adds exactly the ET4K bank and KEY/mode-control addresses
3CD,3BF,3B8,3D8 (24 total). This is acquisition coverage, not proof
every captured operation is emulated (KEY remains unsupported).
Explicit per-board additions can be made without changing the VMM
resource driver. These are **candidate** inventories; verify actual
legacy aliases, setup/subsystem-enable ports (e.g. bus-specific
102h/46E8h), and the absence of additional adapters before native
authorization. No assumption that every board decodes these same
addresses. Future S3 ports only with separate decode qualification;
no OEM S3 debugging/workarounds.

pal_vdd_resources.[ch] owns startup registration, not video data.
Sys_Critical_Init:
  validate inventory and actual system identity
  check both global and local bitmap; refuse any conflict
  globally reserve entire VGA aperture exactly once
  verify assigned bitmap
Device_Init:
  recheck identity + bitmap
  hook all 32 pages
  install each explicitly enumerated port handler, then issue
  global-enable for that port
  REGISTERED (only registration evidence; no execution grant)
Any failure ends in FAILED except already CLOSED. Exact error
and count of successful reservation/hook/enable operations remain.
A failed assignment is not assumed to have modified nothing.
No rollback, deassign, disable or blind retry: 3.1 does not provide
normal uninstallation of these hooks and partial teardown would
be unsafe. Real control entry must abort initialization on failure.
No memory mapping, I/O, capture, scheduler operation, PM mapping or
owner bootstrap in this layer. Sessions close by invalidating gate;
Windows teardown owns reclamation. Identity callback and VMM ops
must be serialized, stable, synchronous and non-reentrant.

Host tests cover both candidate inventories, malformed input,
identity refusal, global/local collision, missing/partial reads,
assignment failure, wrong readback, wrong initialization phase and
system identity, every individual page and port hook failure and
the exact preserved partial counts. Preflight and readback initialize
the aperture DWORD oppositely so an incomplete query cannot pass.

## Public VDD interface catalogue

The assigned VDD device ID is 000Ah. Published RBIL register
service enumeration and Thielen/Woodruff's 3.1 service list agree
on the following 14 service slots; Check_Update_Soon is the
3.1 addition. pal_vdd_abi.h names these constants, not a service
table, export or fake implementations.

| Ordinal | Service | Required direction of real implementation |
| --- | --- | --- |
| 00 | Get_Version | accurate version and resident eight-byte identity |
| 01 | PIF_State | guest mode/options policy |
| 02 | Get_GrabRtn | compatible full screen grab callback |
| 03 | Hide_Cursor | virtual presentation/cursor state |
| 04 | Set_VMType | video display type (not generic VM lifetime) |
| 05 | Get_ModTime | monotonic observed video modification state |
| 06 | Set_HCurTrk | cursor tracking preference |
| 07 | Msg_ClrScrn | actual message-mode text screen |
| 08 | Msg_ForColor | message-mode foreground |
| 09 | Msg_BakColor | message-mode background |
| 0A | Msg_TextOut | bounded message text output |
| 0B | Msg_SetCursPos | message-mode cursor |
| 0C | Query_Access | fresh, real permission check (not cached owner) |
| 0D | Check_Update_Soon | 3.1 notification/update contract |

The Windows-facing VDD has mandatory operating modes beyond the
service table, including control notifications for Sys_VM_Init,
Create/VM_Init, termination, actual display focus, message mode,
system shutdown and reboot. Set_Device_Focus is distinct from
keyboard/execution focus; restrict device-specific requests to
VDD or system-wide focus, validate exact flags/register ABI first.
Deferred callbacks retain generation, never a stale frame.
A VDD focus selection requires full serialization and genuine
native route/producer fencing; never translate a mere VM_Resume
notification into a grant. Message mode is mandatory even during
startup/early errors before normal desktop state exists. Build a
real text-message path, not success no-ops.

The matched 3GR uses the protected-mode entry obtained by the
Windows device API mechanism (INT 2F AX=1684h, BX=000Ah), then
its own VDD/3GR protocol. Our independently authored matched
pair can use its own private state/snapshot protocol, but the
WinOldAp 3GR loader/export ABI is fixed and public behavior must
match. Separate read snapshot leases from mutable VRAM/guest
latches; dirty-clear must condition on generation + modification
version, or updates during rendering will be lost. 3GR receives
read-only coherent snapshot and releases exact lease; no native
ring-0 pointer into backing survives VM destruction. Do not
promise compatibility with proprietary VDD's private grabber
protocol. Full register contracts and structures for Windows 3.1
are not yet all established (3.0 descriptions are a guide, not
a default for 3.1); no production service table or PM entry emitted.

## Remaining work before installable replacement

1. Bind resource gate to audited Win386 shims and actual DDB identity
   plus single-adapter qualification. No new isolated native probe
   yet; no fake reserved-ID VxD.
2. Implement real per-VM protection maps and I/O policy. PM aperture
   writes from our Win16 DRV are a distinct producer; V86 reservations
   do not constrain PM aliases. Qualify scheduler and producer fences.
3. Connect v0243 first-system bootstrap through RG_VideoMap only
   after genuine authority. Preserve current no-raw-map contract:
   selected-owner direct mapping needs explicit latch/scratch and
   driver-cooperation qualification before changing shared rules.
4. Complete message-mode, service register contracts and original
   matched grabber, then first actual replacement only on a disposable
   VM, beginning conservative desktop and full-screen text behavior.
   Keep existing original-resource build and stable driver controls.
No further native test requested this host-only revision; compile
master optional. No VESA, no S3 OEM testing.

## Sources (interface facts, independently authored code)

- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide
  sections 18.2, 19.5, 19.6, 20.3, 35:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Norton, Writing Windows Device Drivers (1992) pp. 283–284,
  307–308, 326–337, chapter 9:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Thielen and Woodruff, Writing Windows Virtual Device Drivers
  (1993), pp. 36–37, 107 (3.1 service addition):
  https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Microsoft KB Q75004, historical VDD responsibilities:
  https://legacyupdate.net/kb/article/75004/inf-routines-in-the-virtual-display-driver
- RBIL table 01273 (device/ordinals) and VMM 01265:
  https://github.com/cirosantilli/ralf-brown-interrupt-list/blob/master/inter61b/INTERRUP.F
  https://www.delorie.com/djgpp/doc/rbinter/it/65/12.html
