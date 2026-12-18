# v0280 — concrete selected system-only VDD, raw-link lab milestone

## Scope and actual selected implementation

This checkpoint is a real native platform implementation for the restricted
first-system-VM test, not a complete multi-VM VDD. Native selected startup
uses `pal_vdd_platform_native.c` to choose exactly one board implementation.
The board selection is a build choice, not detection: IBM VGA 256 KiB, or
the previously qualified 86Box ET4000AX 1 MiB. No probe guesses identity
from arbitrary register values. The card/VRAM and single-adapter configuration
must match in a disposable VM. ET4000AX KEY reacquisition runs through the
guarded board bus in the existing blanked extension boundary (cf. DOS
qualification). No Tseng-specific logic in common Win386 platform policy.

`pal_vdd_system.c` supplies the actual single-system native policy:
allocation via PG_SYS provider, real VMCB client services, one resident
transfer buffer, resource claim and actual callback/VM/roster witness,
system bootstrap, owner routes, exact full-screen system policy, and
native lifecycle. All guest-specific seed and retire policy remains
unavailable in the explicit system-only configuration; no fake seed,
model, retirement proof or guest allocation. Other VM creation is vetoed,
harmless cleanup accepted only for the exact rejected lifetime. Same
physical system focus does not queue an artificial switch that could
overwrite the original firmware snapshot. Foreign device focus is ignored.

Actual native ingress records the control/page/port/event/PM/ring-0
service callback kind, arguments and frame. Every native dispatch
closes it; nested non-query callbacks poison the outer operation, and
a nested Query_Access returns its documented CF denial without granting
access. This is a provenance/serialization check, not a scheduler lock
or independent raw alias proof. The platform additionally verifies
Get_Sys_VM_Handle, Get_Cur_VM_Handle, Get_Next_VM_Handle (exact sole
system), zero VMM reentry and exact selected callback. No native
blocking/simulated VM execution is introduced. This branch is explicitly
for a clean single-CPU Win386 lab with no foreign raw-video VxD/IRQ
producer, no other VDD and no running DOS guests. VDD-only authority
and normal PM aperture behavior are still native qualification work;
PTEs and roster alone cannot prove absent third-party ring-0 producers.

The existing shared owner/map, actual physical I/O and page routing,
scratch/witness mechanisms and firmware capture remain in use. No
permanent untracked mapping, private selector, D000 UMB, VESA or
chipset-specific exception has been introduced. Single-system mode
refuses unqualified private/native instruction retirement, rather
than claiming it knows debugger/interrupt-shadow semantics.

## BIOS data and shutdown

The first capture is restricted to DOS mode 03h, 80 columns, 25 rows.
The platform reads exactly the legacy video BDA fields already used
by the firmware text-seed design (0040:0049..0066, 0084..008A). Before
publishing the boot authorization it checks current native VM, real
VMCB high alias, matching low/high PTE PFN/access, and two matching
readbacks. Neither registry creation nor boot policy grants access.

During Sys_VM_Terminate the registration is retained: DOS cleanup
may still perform native I/O/page operations. System_Exit calls the
real router BEFORE closing registration. The single-owner candidate
requires its exact original capture, snapshot serial one; it fences
page/port routes and revokes physical ownership without overwriting
the captured DOS image with the desktop. It then restores the full
original VRAM, register/access/latches (normalized startup phases)
using existing verified board transfer/restore, closes its switch/bus
routes, writes only the saved video BDA slices using checked dword
RMW of the actual high alias, verifies the results in both aliases
and releases the detached backing. Neighboring BDA bytes stay
unchanged. No grant or lease reuse follows teardown. Runtime must
not pretend a faulted or partially restored image is graceful.
Terminal VMM exit notifications cannot fail: the native boundary
records failure and permits VMM teardown rather than recursively
invoking Fatal_Error_Handler during exit. This still needs real
Windows shutdown qualification; a crash may leave uncertain hardware.

Relevant historical contract (facts only):
* DDK Windows 3.0 Virtual Device Adaptation Guide, section 17.5
  (System_Exit/Sys_Critical_Exit) and VDD-specific lifecycle discussion:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
* Same guide, Chapter 32 Fatal_Error_Handler, non-returning error
  exit and optional ASCIIZ diagnostic.

## Services and link status

Only explicit system-only config may omit unimplemented service
providers. Query_Access always denies in this candidate (no external
raw-access lease), selected identity/version is real, and VM type
policy permits full-screen system only. Other unsupported requests
go to the existing terminal refusal rather than dummy returns.
The PM entry exists but no OEM PM requests, matched grabber, real
modification timer, or message-mode renderer are claimed. Windows
may require these at startup. The 3.1 Check_Update_Soon ordinal of
0Dh is established by its published service list, but the service
argument/result contract has not been established (see v0278).
Strict build still needs its actual implementation. The explicit
LAB option includes an original non-returning diagnostic failure
entry for that ordinal; it prints a clear reason if called and never
claims successful service completion. It is not included in a strict
build. This is a limited experiment, not a complete supported VDD.

The actual freestanding 32-bit GNU relocatable link graph uses the
same manifest and board choice as native build. Strict VGA and ET4K
now have just one deliberate unresolved service:
`PAL_VDD_CHECK_UPDATE_SOON_SVC`. Both explicit lab graphs have zero
undefined symbols. Source-to-GNU assembly audit checks the lab failure
entry bytes, diagnostic string and relocation. There is no ordinary
C runtime or foreign chipset dependency. Open Watcom is unavailable
in the host environment; this does not establish the actual OMF
link or Windows LE loader behavior.

## Required next native evidence (build only, DO NOT INSTALL)

On the user's Ubuntu/Open Watcom host, with v0280 applied over v0279:

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab

This selects the explicitly restricted ET4000AX/1 MiB profile and raw
link; the VGA 256 KiB alternative is `--board vga`. No external platform
source is required now. Strict mode refuses without a real supplied
`--update-service`; the opt-in lab option is NOT a real service. The
native-all inventory includes both provider macro variants and all
board-specific translation units but doesn't run this experimental raw
link or install any output implicitly.

If built, preserve and send back:
* build/vdd-raw/et4k/PALVRAW.386
* build/vdd-raw/et4k/PALVRAW.MAP

If build fails, return compiler/linker output instead. Actual native
raw LE is necessary to inspect extent, DDB export/data, loader and
fixup encodings, and implement/check the replacement-specific LE
compatibility packer. Do not copy PALVRAW.386 into Windows or edit
SYSTEM.INI. No VM experiment is requested yet. First system boot,
actual entry/PM alias/port/fault/teardown validation, and required
service functions follow the audited native artifact. No additional
D000 reservation/diagnostic.

## Validation

- `make test-all`: 439 PASS lines, exit 0.
- Focused video-register/selected-platform suite: 99 PASS lines.
- Fresh 32-bit resident strict and lab graph audit for each board: PASS.
- Native build inventory: 193 planned jobs, both selected macro variants;
  host mock orchestration tests PASS. Stack-protector-strong generic
  VGA-only link PASS.
- No real Watcom or Windows execution in this environment.
