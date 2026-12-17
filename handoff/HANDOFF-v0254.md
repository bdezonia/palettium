# v0254 — fixed system physical aperture grant

Continue v0253. Implement _PhysIntoV86(A0h,actual system VM,
A0h,16,0), no guest handle/range selection or permanent alias.
Fresh read-only all-VM PTE audits before map, after map, after
descriptor activation: exact system A0..AF physical frames
and P/U/W, system B0..BF and all guest apertures denied.
Reuse v0250 roster/preflight/readback in audit and fence.
Mandatory actual hardware/mode + persistent route authority
callback in addition to external serialized scope and logical
RG system ownership; no affirmative native implementation.
Do not confuse an audit with a port or full scheduler fence.

Latch possibly mapped before service; failure terminal.
Explicit one-shot containment under re-established scope can
revoke all V86 pages despite unknown descriptor (no arbitrary
rewrite); distinct CONTAINED only if descriptor verified closed.
Never recover/reopen from FAULT or infer full PM/port closure.
Existing selector-first normal closure and producer drain retained.

See docs/v0254-vdd-physical-grant.md. System high alias and
current low are shared with V86; actual effective PM access,
PDE/TLB and nested execution, other aliases, new VM inheritance,
mode/port routes still unqualified. Next: concrete resident
route/producer interval coordinator and native access proof,
including lifecycle before allowing genuine driver calls.
Do not introduce persistent raw grants across arbitrary system
execution or modify __A000H. No VESA or S3 OEM development.
No production DRV, SYSTEM.INI or native test request now.

Validation: make test-all exit 0, 360 PASS lines (26 scenarios
per chipset in the two physical aperture fixtures); final
focused suite exit 0. Exact GNU translated instruction bytes
for six LDT/physical aperture shims and seven existing fence
shims. Mock native master passes, 168 staged jobs. GCC C89
freestanding 32-bit syntax/layout check with Watcom keyword
and limits.h stand-ins passes for both C modules. No Watcom
compiler / native VM execution available here.
