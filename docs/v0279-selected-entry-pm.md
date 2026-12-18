# v0279 — selected native entry, PM client transport and raw-link recipe

## Resident selected entry

The actual DDB control bridge now calls a resident selected implementation
instead of requiring three unrelated context globals from an eventual board.
`pal_vdd_selected_native.c` owns the single runtime, control, I/O and switch
contexts. At Sys_Critical_Init its selected composition obtains exactly one
`PAL_VddSelectedConfig`; it binds runtime, ring-0 services and PM gateway
before allowing the existing reservation/control state machine to run.
The configuration constructor must not perform hardware I/O, memory
allocation, hooks or VMM reentry. All pointer members refer to resident
objects. An incomplete composition vetoes before resource claims; a failed
lifetime cannot retry, and later control messages cannot run a partially
bound instance. System startup, ownership and VM lifetime behavior are
unchanged. An explicitly unavailable firmware text seed remains the supported
way to start system-only with no DOS guest creation.

The single required provider `pal_vdd_platform_config` is not a dummy and
does not yet exist. It remains the concrete work needed to turn the selected
shared entry into a native card/OS implementation. Board-specific behavior
stays behind the existing VGA-plane/chipset profile operations; the new
selected and PM code does not include a Tseng header.

## Protected-mode client-frame transport

The PM API thunk takes VMM's EBX (VM handle) and EBP (client register structure)
and preserves the native callback register/flag envelope. In contrast to
ring-0 VDD services, a PM API's replies go to the VM's client register frame.
The protected-mode common prefix, through SS (0x38 bytes), is used rather
than the V86-only segment tail. The actual selected provider must qualify
this ABI in an Enhanced-mode run. References for callback conventions:
Windows 3.0 DDK Virtual Device Adaptation Guide, client register structure
and PM API entry; Thielen, Writing Windows Virtual Device Drivers (1993),
client register structure and PM API discussion; RBIL INT 2Fh AX=1684h
BX=000Ah VDD protected-mode API. See v0278 for URLs. No OEM code copied.

The gateway requires independently qualified current system physical owner,
an active/drained map, native registration, no conflicting control/page/
switch or bus operation, actual platform scope and matching VMCB client
pointer. The current scope is deliberately system-only and physical-owner
only; neither a general PM API nor an authority for alternate aliases is
claimed. Endpoint PTEs must be writable, with stable access/PFN; VM and
selector checks reject V86 and null CS. Policy receives an immutable
request, with no ability through the reply to change control flow, client
stack, segments, or arbitrary flags. Only selected EAX/EBX/ECX/EDX/ESI/EDI
and carry can be changed. All outputs validate before first store, then
scope, frame bytes and PTE identity are checked again before and after
each permitted store. Partial or failed publication is terminal to this
callback, not a normal return or retry.

The provider must know the matched API function's exact contract, including
any independently qualified buffer access. No OEM grabber/API compatibility,
initialization handshake or supported functions are claimed yet. There is
no fake version reply, PM mapping grant, private replacement selector or
raw port permission introduced here. The V86 API slot is deliberately zero
for the current PM-only staged implementation, consistent with the PM
VDD API listing; no V86 service is advertised. Confirm the complete native
contract before any broader compatibility claim.

## Real raw link path

`windows/win31/vxd/resident-sources.txt` is the single explicit resident
source manifest used by the GNU graph audit and the Watcom raw-link recipe.
The graph separately cross-checks the complete C set used by host tests.
Base VGA never compiles or links Tseng sources; ET4000AX adds the existing
extension modules. The DDB and service table use resident DATA (writable
DDB by loader), not CODE. All actual native thunk and DDB offsets are
checked using source-to-GNU assembly translation and exact byte/relocation
fixtures.

Inventory example (without a compiler):
    python3 tools/build_win31_vdd_raw.py --board vga --list
    python3 tools/build_win31_vdd_raw.py --board et4k --list

The eventual raw Watcom link requires the actual selected platform C
source and the actual 3.1 Check_Update_Soon assembly implementation:
    python3 tools/build_win31_vdd_raw.py --board et4k \
      --platform <selected-platform.c> --update-service <service-entry.asm>

The names in angle brackets are REQUIRED future sources, not runnable
commands or placeholders to add. No provider is selected implicitly and
the recipe refuses to build without both. It emits only a board-specific
`build/vdd-raw/<board>/PALVRAW.386`, plus map and response file; no
production filename, installation, or call to the isolated PALRET packer.
Failed builds remove their raw output. Watcom is unavailable in this host
environment: command planning/manifest/preflight are tested, but actual
OMF and raw LE must still be linked and inspected, and a replacement-VDD
compatibility packer/audit is still required.

Both actual 32-bit freestanding GNU relocatable graphs now have exactly:

    _pal_vdd_platform_config
    PAL_VDD_CHECK_UPDATE_SOON_SVC

No other undefined symbols, including generic C runtime or chipset
dependencies. This is a link-graph count, not a measure of functionality.
The first unresolved symbol covers substantial actual platform policy:
native control and PM alias authority, board/profile selection, BIOS and
clock source, real service/PM contracts, matched grabber and message mode,
and shutdown/terminal disposition. The second is a named but not yet
contract-qualified Windows 3.1 service. Do not resolve either with dummy
success. No installable VDD, no new upper-memory reservation, no native
PALRET repetition.

## Next checkpoint: first selected system boot

Prioritize a real selected platform (native ingress, actual board profile,
resource authority and ordinary system-owner PM aperture routes). Qualify
the PM API and necessary public service providers with real Windows/DRV
contract. Add actual teardown, and link/audit/pack the raw LE, with a
disposable first system boot (no DOS guests until qualified). Bring guest
seed, private execution, timed refresh and focus transitions online after
that rather than expanding speculative host abstractions. Reuse existing
VGA/ET4000AX host and actual isolated PALRET evidence. The ultimate
architecture remains a reusable OS-independent graphics core, common
VGA virtualization policy and small per-board backends.

## Validation

- `make test-all`: 437 PASS lines including all standalone regression
  targets (full suite exit 0).
- Selected-system/PM regression rerun with complete six-GPR output
  coverage: 97 PASS lines (exit 0).
- Both native DDB/entry and real resident graph independent GNU audits PASS.
- Stack-protector-strong generic VGA-only link PASS.
- `make native-list`: 186 planned jobs (no native tools executed).
- No Open Watcom installation here; raw-link recipe was not executed.
  No new real Windows/86Box run and no installable image delivered.
