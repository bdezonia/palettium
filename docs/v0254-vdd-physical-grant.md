# v0254 — bounded system physical aperture grant

Continue v0253. The prior aperture lifecycle checked PTEs installed by
an external future mapper. This revision implements the actual fixed
Win386 service boundary for the candidate system PM aperture, plus
complete read-only V86 alias audits and explicit terminal containment.
No production driver change, no actual VDD installation or native
qualification yet.

## Native contract

- `_PhysIntoV86(0xA0, actual_system_vm, 0xA0, 16, 0)`:
  VMM device 1, ordinal 005E. All addresses are *page numbers*,
  not byte addresses or memory allocation handles. Contiguous
  physical A0000h..AFFFFh maps to the same 64 KiB V86 range in the
  selected system VM. Fixed arguments in original assembly; only
  the validated actual VM handle is passed in. No B000/B800 mapping,
  arbitrary caller-selected PFN, global permanent mapping or guest
  service. 16 pages, not the full 32-page VGA hook range.
- Documented service attributes are present/user/write, the
  accessed/dirty bits reset and page type PG_SYS. The existing
  `_ModifyPageBits(vm, A0h, 32, ~7, 0, PG_HOOKED, 0)` explicitly
  returns physical mappings to the hooked not-present policy.
  The whole preassigned A0..BF range must have registered fault
  hooks; this is not a general arbitrary-linear memory operation.
- VMM performs the actual mapping changes; Palettium does not edit
  page tables directly or use a separate `_MapPhysToLinear` alias.
  VMM return value is not proof of the required complete mapping;
  inspect fresh high/low PTE copies. No assumption about physical
  cache policy, effective PDE rights, actual TLB invalidation or
  ability of a Win16 client to load/dereference the high-alias LDT
  selector. Native tests of those properties still required.

References (ABI facts, original implementation):
[Windows 3.0 DDK Virtual Device Adaptation Guide, PhysIntoV86 and
ModifyPageBits](https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/)
(memory-management service descriptions);
[1992 Norton, Writing Windows Device Drivers, p. 345, PhysIntoV86
prototype](https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=356);
[1993 Thielen, Writing Windows Virtual Device Drivers, p. 37,
hooked video page example](https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf#page=56);
[RBIL ordinal table](https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html).
The 3.1-era references corroborate the 5-argument interface and
zero flags. They do not prove this candidate PM alias is valid.

## Complete audit, separate from changing mappings

Refactor the exact stable-roster preflight and PTE readback of v0250
into shared internals. `pal_win31_vdd_audit_v86` performs no page or
port mutation. Two fixed policies only:

| Policy | Actual system high + current low | All other V86 high | Result |
| --- | --- | --- | --- |
| closed | All A0..BF P/U/W clear | All A0..BF clear | V86_CLOSED |
| system A000 | Actual system current; A0..AF PFN A0..AF, P/U/W set; B0..BF denied | All A0..BF denied | SYSTEM_A000 |

Validate exact live VMM circular roster against the registry, read
every actual VM high alias plus current low alias, recheck roster
and required scope. The copied PTE buffer is seeded with invalid
values to reject short copies. Page/VM diagnostic identifies first
failure. The audit never claims port-trap issuance; the mutating
fence retains that separate count. Reports identify the current
VM for the low alias. Other PTE status bits (including accessed/
dirty) are not interpreted as authority.

## Grant and revoke order

`pal_win31_vdd_aperture_open` now takes mandatory pure resident
authority callback and an audit report. Separate from v0250
serialized scope: the actual physical VGA hardware is owned by
Palettium, the active hardware mode is qualified for A000, and
system V86/nested execution, other PM routes and raw port access
must stay excluded throughout the grant **including any later
producer admission** until revocation. In particular a new VM
must not inherit a live system mapping. The logical RG map
physical owner alone cannot establish this. No affirmative native
implementation is supplied; no path from guest API to this grant.

1. The exact system VM/generation is current, private selector and
   high alias still valid, producer drained, logical system owner,
   external authority and serialized scope true. Nonpresent
   descriptor readback. Audit all VMs completely denied, even
   when the instance previously recorded FENCED.
2. Mark possible raw effects *before* the fixed physical mapper.
   Failures may be partially mutating. Check authority again,
   audit actual system/guest PTEs. Do not activate descriptor if
   any frame/rights/range/roster check fails.
3. Check descriptor still nonpresent, set only its present bit.
   Verify readback, repeat all-VM system-only audit and authority.
   Only then return OPEN. No producer admission, selector delivery,
   port untrap, actual hardware operation or resume here.
4. Normal revoke remains descriptor first after producer drains,
   then full v0250 all-VM V86 fence and readback; clear raw-effect
   latch only on verified completion. Can close from another
   registered current VM without forcing a task switch.

The component makes only one map call per successful opening.
Do not treat the latch as a global safety proof; when no map
was attempted, unrelated or stale mappings may still be open.
On failed or uncertain post-attempt operation the instance is
terminal FAULT and the platform must retain exclusion. Never
retry or reopen the failed object. The last attempted audit
report is diagnostic, not current proof after subsequent failure.

## Terminal containment, not recovery

After a partial grant/revoke, caller may explicitly invoke
`pal_win31_vdd_aperture_contain` once with exact identity and
re-established serialized scope. If the descriptor matches the
known present form, attempt to close it; if it is already known
closed, leave it alone. Never rewrite unrecognized descriptors.
Even if descriptor closure cannot be established, deny the
actual V86 aperture with the existing full fence if scope is
intact. Fresh readback independently records closure. Successful
V86 fence can clear our raw-effect latch even if descriptor
remains unknown; return a descriptor failure in that case.
A separate CONTAINED result requires both verified descriptor
closure and V86 fence. Neither disposition permits regrant,
producer resume, selector recycle or owner transfer. State stays
FAULT. If scope is unavailable before any containment mutation,
the caller must retain quarantine; if the one authorized attempt
fails, no further retry. This is deliberately not transparent
rollback or proof of all PM aliases/port rights.

## Integration implications

Do not hold a raw system grant across arbitrary system-VM
execution just because system is logical owner. The shared high
alias also describes V86 memory; existing KERNEL selectors or
nested BIOS/V86 execution might still access the VGA aperture.
The private LDT is a narrowly owned *descriptor*, not a
security boundary within the system VM. Plan controlled
synchronous producer intervals (not per-pixel calls), with
explicit enter/open, leave/drain/revoke, plus lifecycle/IRQ
scope and guest creation policy. If persistent access is useful
for speed, qualify it separately after the restricted route
works. No ad hoc scheduler suspensions; system VM is not a
suspendable guest. Need a complete resident physical route,
including ports and fault resolution, before connecting actual
DRV rendering or exposing a selector to clients.

Still no independent VDD deployment, public VDD/grabber API
implementation, guest fullscreen physical route, or production
SYSTEM.INI/DRV changes. Next: implement the real resident route
and producer interval coordinator with route-proof callback,
including no inheritable mapping on new VM creation and
bounded physical I/O; qualify native PM selector access under
Win386 before enabling normal driver calls. Keep generic C89
renderer and existing VGA/ET4000 shared hardware path. No VESA
or S3 OEM acceleration changes.

## Host validation

VGA and ET4000 host owner/registry, map and producer actual
C fixtures; VMM service/mapping state mocked. 26 scenarios per
chipset: missing proof, active producer, invalid descriptor
allocation, wrong generation and high alias, guest current,
busy logical map, roster mismatch before/after map, stale guest
mapping, incorrect PFN/low permission, guest/B000 leak, short
PTE copy, map service failure with partial effects, loss of scope
and of authority, descriptor set failure/corruption, post-set leak,
normal revoke and failures, one-shot containment and unknown
descriptor. Normal reuse of same selector, no second allocation;
no physical bus I/O in these tests. Exact service instruction
bytes verified using strict translated GNU assembler fixture
(no Watcom OMF or LE execution).
