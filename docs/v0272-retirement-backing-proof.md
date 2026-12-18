# v0272 — Win3.1 backing and client-frame proof, with native diagnostics

## Actual v0271 result after a clean reboot

The user initially saw the Windows 3.1 startup UMB conflict at D000,
and subsequently a splash-screen stall without the diagnostic. A
cold reboot and reapplying the same isolated test configuration
allowed Enhanced mode and PALRET to run. Do not infer a persistent
Windows configuration fault or require different addresses. Preserve
the original report in handoff/evidence/v0271-native-PALRET.TXT:

    Enhanced detection AX=0A03
    Before AX=5254 BX=0271 state=5 reason=2 retired=0 first_flags_hi=0000 last_flags_hi_low=00 faults=0
    Reservation detail=1 (eligible) observed=0FFF system_D0_PTE=000D0007
    Device_Init global_C0_DF=00010000 system_C0_DF=00010000
    Critical_Init pre_C0_DF=00000000 post_C0_DF=00010000
    Result: REFUSED: DIAGNOSTIC NOT READY

This is actual native proof of the early free-to-assigned transition,
its persistence in the global and system-VM claims, and hook
installation. The system D0 PTE is identity mapped after our
reservation (no read/write/map of that system address by PALRET).
The guest preparation refused with reason 2 (allocation admission);
the guest claim check, ARM and both actual page fault completions
have not executed. The old compound allocation predicate cannot identify
the precise cause. This is progress, not a retirement PASS.

Microsoft's Windows 3.1 README.WRI, archived as KB Q83063, section
4.2 documents the startup UMB conflict the user saw
(https://jeffpar.github.io/kbarchive/kb/083/Q83063/). The Resource Kit
specifies EMMExclude syntax and its 16 KiB rounding (v0271 discussion
in chat), not ownership. A fresh boot in the disposable snapshot
was necessary for the observed successful report. Do not change
the established settings again or broaden the declared range.

## Correct the undocumented U/S predicate

Microsoft KB Q78325, "Ring Protection Under Windows 3.1"
(https://jeffpar.github.io/kbarchive/kb/078/Q78325/), distinguishes
the 80386 page-level user/supervisor protection capability from
what Windows 3.1 actually implements. It explicitly states that
this general protection is not implemented in Windows 3.1.
Norton et al., _Writing Windows Device Drivers_ (1992), p. 339
(https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=350)
defines PG_SYS as globally owned pages that can be assigned to a VM;
it does not guarantee a supervisor-only PTE. The native PG_SYS fixed,
zeroed allocation service shims are already qualified (v0237 PALMEM,
v0238 PALBACK, v0246 PALMAP). PALMAP uses the same exact allocator
and size/linear-address checks, then a present source PTE and equality
of source and mapped frame. It does not require U/S=0.

v0269–v0271 PALRET added a requirement that system backing and the
VMM client frame PTEs have U/S=0. That is an unsupported additional
premise on Win3.1 and is a plausible explanation of reason 2, not
a confirmed diagnosis until a raw PTE is observed. v0272 no longer
interprets U/S as ownership of either an allocated PG_SYS page or
a VMM-supplied client frame. No general Windows memory-protection
guarantee is claimed. A controlled V86 client cannot use a flat
linear pointer above 4 MiB; this is NOT a security isolation boundary
against arbitrary protected-mode Windows clients.

For backing, require the actual fixed PG_SYS returned handle (not
the VMM NUL handle), 1-page size, exact matching nonzero linear
address from the two services, alignment, address >=4 MiB,
successful PTE copy with present+writable and physical frame
>=1 MiB. Initialize only this allocated page. Keep same frame
proof before mapping/remapping and before final sentinel check.
A failed query or unwritten PTE buffer is not proof. No additional
physical or system D0 access.

For the actual client frame, require the checked current VM,
VMCB-provided high alias and candidate frame, correct alignment
and range, exact same pointer as the actual INT2F callback at ARM,
stable pointer/high alias subsequently, present writable PTEs
for both frame endpoints, expected CS/flags and exact code bytes
on the same underlying low/high guest PFN. All original guest
alias access and exact fault/retry/retirement/revocation predicates
remain. The only page access bit no longer required to be clear
is U/S for native backing and client-frame PTEs; all three bits
still must be clear at both closed target aliases. In particular,
a successful service return with no written PTE cannot now falsely
certify a closed mapping, present source, or valid stopped-VM revoke.

## Additional read-only report fields

The separate allocation queries are available before ARM, even
when preparation refused. Allocation detail numbers: 0 pending,
1 eligible, 2 no handle, 3 NUL handle, 4 no address, 5 page count,
6 address mismatch, 7 linear range/alignment, 8 PTE query,
9 PTE access, 10 physical frame. Page count low word, allocated
and _PageGetSizeAddr linear addresses, and raw initial PTE are logged.
No PTE value is meaningful until its query is attempted; FFFFFFFF
is the poison for a missing/unwritten PTE.

After a returning ARM/fault/finish attempt, log the client detail,
last ARM stage, actual callback frame address, VMCB client pointer,
high alias, both raw frame PTEs, candidate code and physical frame
base. Client detail 0 pending, 1 eligible, 2 current VM, 3 high
alias, 4 frame address, 5 callback mismatch, 6 frame changed,
7 first PTE, 8 last PTE, 9 CS mismatch, 10 flags. ARM stages:
0 pending, 1 client, 2 code range, 3 code alias, 4 code frame,
5 exact bytes, 6 guest claim, 7 mapping, 8 closure, 9 armed.
At each stage a refusal returns before the subsequent operation.
Only report per-guest allocation and frame diagnostics to its
exact guest. Native error before the test returns may still leave
only the flushed Before/Allocation lines in PALRET.TXT.

## Native test and forward plan

Use same fixed diagnostic page and configuration, disposable
snapshot and complete DOS/Windows reboot (not just restarting WIN).
Build both PALRET components and copy both fresh artifacts, expected
BX=0272. Run one fresh DOS prompt, PALRET.EXE once, send report.
If startup fails, restore known-good snapshot; do not force a
claim or scan other upper-memory pages. Remove diagnostic and
temporary configuration once concluded.

D0 is solely a controlled diagnostic, never a production
requirement. The reusable production video path owns the natural
chipset-provided video aperture (e.g. A0000-BFFFF for VGA), not
arbitrary upper memory. Continue using the now-qualified early
reservation for this one bounded test, then retire the D0
dependency from production (which never acquired it) and
optionally prune obsolete diagnostic scaffolding after recording
native results. No chipset-specific or production VDD changes
in v0272. Next on true native retirement PASS: bind the shared
frame/access-completion path to the live video owner byte/latch/
scratch transaction. If a native predicate refuses, use the
precise diagnostic evidence; no blanket removal of gates.
