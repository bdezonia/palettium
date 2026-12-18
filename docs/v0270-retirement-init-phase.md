# v0270 — correct PALRET initialization phase and diagnose D0 refusal

## Actual v0269 native result

The user built the two Watcom components (W124 warnings for tautological
32-bit range comparisons), copied the new diagnostic and ran it in a
Windows 3.1 Enhanced DOS prompt. Evidence:
`handoff/evidence/v0269-native-PALRET.TXT`.

    Enhanced detection AX=0A03
    Before AX=5254 BX=0269 state=5 reason=1 retired=0 first_flags_hi=0000 last_flags_hi_low=00 faults=0
    Result: REFUSED: DIAGNOSTIC NOT READY

The packed VxD loaded and its multiplex reply matched the version.
Reservation refused before any access, fault, or retirement. This
does not prove real D0 page ownership, client-frame ABI or instruction
emulation. v0269 combined current-VM, claims and original PTE checks
into reason 1, so the particular predicate cannot be recovered.

## Correct phase from period documentation

Norton et al., _Writing Windows Device Drivers_ (1992), printed
pp. 117–119, especially the Device_Init discussion:
https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=129 .
The system VM exists and its handle is supplied in EBX at Device_Init;
the earlier Sys_Critical_Init runs with interrupts disabled and does
not establish that same current/system VM context. This makes
v0269's mandatory current-VM check at Sys_Critical_Init an unsound
premise, a likely (but not proven) explanation of the refusal.

Thielen, _Writing Windows Virtual Device Drivers_ (1994), p. 36:
https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1994.pdf#page=55 .
Global V86 device page assignment is permitted beyond the earliest
initialization phase, when the range is globally unassigned. Norton
pp. 307–308:
https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=318
documents the global and per-VM claims bitmap, set bit meaning already
assigned, including a nonzero return on a successful query.

v0270 makes Sys_Critical_Init observation-only, with zero service
calls; moves the whole gated claim/PTE check, exact D0 assignment
and hook installation to Device_Init. Actual Get_Sys_VM_Handle
comparison still comes from the existing audited control wrapper;
current VM equality remains mandatory. Preflight and postassignment buffers begin with conservative
values, so even an unwritten output cannot certify a free or claimed
page as appropriate. No check is bypassed, no
change to candidate address, no arbitrary page search, no physical
map. Read-only diagnostics are available even if no hook was installed.
Global assignment refusal is reportable only after a fresh global
query proves that D0 is still unclaimed; unknown, partial assignment,
or failed hook still vetoes init. If VMM legitimately considers
D0000h unavailable, no attempt is made to force ownership.

This correction also raises a question for staged selected-VDD
initialization in pal_vdd_resource_native.c: its Sys_Critical_Init
system/current assumptions must be audited against confirmed native
phase behavior before production use. Leave that uninstalled route
unchanged in this diagnostic revision; do not treat PALRET's isolated
qualification as video resource registration proof.

## New report

The same Before/After result and raw fault flags are preserved. New
read-only queries report:

    Reservation detail=<n> (<label>) observed=<hex> prior_D0_PTE=<hex>
    Preassignment global_C0_DF=<hex> system_C0_DF=<hex>

Detail codes (all values decimal):

| Code | Meaning |
|---:|---|
| 0 | pending |
| 1 | pre-assignment checks passed |
| 2 | current VM did not match checked system VM |
| 3 | global claim query failed |
| 4 | D0 globally assigned |
| 5 | system VM claim query failed |
| 6 | D0 assigned in system VM |
| 7 | original low D0 PTE query failed |
| 8 | present writable D0 PTE |
| 9 | present foreign-frame D0 PTE |
| 10 | assignment service refused and global readback remains unclaimed |

Observed bits (hex):

* 0001: Sys_Critical_Init seen.
* 0002: Device_Init seen.
* 0004: system handle comparison passed.
* 0008: actual current VM matches.
* 0010: global claims copied.
* 0020: system claims copied.
* 0040: original D0 PTE copied.
* 0080: assignment returned success.
* 0100: global postassignment readback verifies D0 assigned.
* 0200: hook installed.

Only trust a raw claim word or PTE if its observed query bit is set.
Claims are word 6 (pages C0h–DFh), D0 mask 00010000h. Original
PTE check has identical safety policy to v0269: absent or present
read-only identity only, with operator-verified unused nonvideo
range. Report detail 1 alone does NOT mean assignment or hook
succeeded; check observed mask (normally 03FF) and state READY.
Querying these diagnostics changes no state or mappings.

## Watcom warnings

The v0269 W124 lines in shared `rg_v86_byte.c` compared native
32-bit unsigned longs to their maximum. These are not errors.
Use C89 UINT_MAX/ULONG_MAX guards: check widened fields on hosts
where they can exceed native limits, omit comparisons that are
tautologies on Watcom. New host tests reject 33-bit flags and GPRs
and 17-bit selectors where representable. Generic decode accepted
instruction classes and RF policy are unchanged.

## Next native step

Apply v0270 over v0269. Rebuild **both** files (protocol version
0270), copy the new binaries, and follow the same controlled
snapshot/exclusion/Enhanced-mode DOS prompt procedure in
docs/v0269-native-retirement-probe.md. No change to Windows
configuration, chipset or page selection required. Only if user
has verified D0000h–D0FFFh unused and upper-memory managers disabled.
Do not force assignment or broaden EMMExclude if refused; report
PALRET.TXT, including the new reservation lines. Expected version
BX=0270. A completed successful test still requires two faults/two
retirements and client DX:AX=12365A7B. On native success the
next stage is the shared live byte/latch/scratch mediation boundary.
