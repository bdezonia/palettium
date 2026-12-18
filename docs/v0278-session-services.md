# v0278 — VM lifetime, ring-0 services and resident link graph

This checkpoint integrates the existing firmware seed and VM backing with the
selected runtime, rather than adding another diagnostic. It also resolves 13
of the 14 original DDB service entry symbols with real register-preserving
dispatch. Both IBM VGA and ET4000AX are exercised. No new chipset-specific
logic is added to the Windows layer.

## VM lifecycle

The optional selected session configuration supplies stable caller-owned guest
records (metadata capacity is a platform choice), exact per-notification native
scope, BIOS readback, board-defined extension objects, and actual private
model binding/rebase. The runtime captures the immutable text seed inside
the first authorized hardware capture and finalizes it only after successful
system image restore and route arm. A text seed is not manufactured from a
later Windows desktop. If the platform explicitly certifies that a qualified
firmware text image is unavailable, system-only bootstrap is permitted; new
DOS VM creation is vetoed without allocation or grant. Actual source/seed
failure is not treated as this explicit unavailable case.

Create_VM allocates independent full VRAM backing, attaches the exact native
generation as CREATING, then closes and verifies the complete stable roster
including the new VM. VM_Critical_Init installs and verifies compatible BIOS
data, constructs and verifies the full private text image, publishes it,
binds/rebases the board model and marks the guest runnable. VM_Init records
initialization. Native early Resume without preceding Suspend is accepted only
for a fully ready guest. No creation or resume implicitly selects hardware.
VM_Terminate does not revoke execution needed for real-mode cleanup;
VM_Not_Executable and Suspend use the actual map/owner fence. Destroy unbinds
the private model, detaches the exact stopped generation, and releases backing;
a failed free retains a detached record instead of reusing it. An exact queued
voluntary focus target is canceled before its lifetime halts; stale tickets
cannot act on recycled handles. Initial scope and actual VMM roster semantics
still require native selected-VDD qualification. Guest model timing is rebased
on new snapshots; actual native clock advancement is still a platform task.

Same-owner route verification recloses direct mappings before the closed-map
arm check; an active unchanged owner is not required to invent a freshly
restored scratch shadow. Real owner-map readiness and the existing conservative
scratch coverage remain required.

The existing native PALMEM allocator shims now have a production-facing
PG_SYS page provider. It checks exact size/address readback and page alignment
before exposing memory. A malformed nonzero handle remains an owned lease
for release; a failed free does not discard it.

## Ring-0 service ABI

13 original C89 service bridges preserve the push-all register envelope:
0..12 inclusive. GET_VERSION returns the selected implementation's own
resident identity/version, not a fake matched grabber version. PIF, cursor
visibility, VM type and tracking state are per lifetime; PIF/type policy requires
a real platform callback. GET_MOD_TIME, GET_GRAB_RTN and message services
require real native providers, not invented timestamps, callable addresses,
or successful no-op messages. QUERY_ACCESS reports documented CF denial
unless exact current physical owner, map and native access authority all
pass, without opening a mapping. Only documented output registers/flags change.
Unchecked non-refusable services use the existing explicit bring-up fatal
path; no completed grabber or message-mode renderer is asserted. The 3.1
CHECK_UPDATE_SOON ordinal remains intentionally unresolved: name/ordinal
evidence is not the parameter/result contract. PM/V86 API entries also remain
unresolved; do not pretend that the ring-0 service convention is the client
register API convention.

Interface references (facts only; no sample source implementation imported):
* Windows 3.0 DDK Virtual Device Adaptation Guide, §§17.4, 35.2–35.3:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
* Thielen, Writing Windows Virtual Device Drivers (1993), p. 107: 14 service
  names including the 3.1 addition:
  https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
* RBIL INT 2Fh AX=1684h BX=000Ah: PM API separate from ring-0 services.
  https://thelp.zdrojak.dev/?file=Norton+Guides%2Frbint.json.gz&topic=3761447

## Link milestone, not an installable device

The GNU 32-bit freestanding relocatable link combines actual C sources and
translated resident assembly, including the DDB, all resource/fence/bus/
switch/allocator shims and 13 public service thunks, separately for base
VGA and ET4K. Small resident C memory primitives remove ordinary C runtime
dependencies. The only unresolved symbols in each graph are:

    PAL_VDD_CHECK_UPDATE_SOON_SVC
    PAL_VDD_PM_API
    PAL_VDD_V86_API
    _pal_vdd_control_context
    _pal_vdd_io_context
    _pal_vdd_switch_context

These six symbols represent substantive remaining work, not merely names to
stub. The real selected platform must define and initialize resident contexts,
prove actual board identity and startup authority, qualify ordinary PM mapping
and scheduler/debug scope, provide BIOS/clock policy, real shell/message mode
and matched grabber behavior, and terminate/revoke correctly on shutdown.
The V86 API slot may be absent if the actual Win3.1 client contract establishes
that only PM is present; do not guess it. After that, a native Watcom LE link/
audit and disposable actual first boot are required. A host relocatable link
does not validate OMF, LE loader layout, actual Windows service ordering or
hardware. No new D000 reservation or PALRET run.
