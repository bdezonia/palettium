# v0247 — replacement VDD resources and public service inventory

v0246 native result all PASS: A/B segment 1000h, separate generations
1/2, full 4096 bytes correct each, B remains correct after A exits
with revoked=1/freed=1. Reports preserved in evidence. v0245 port
native already accepted. Do not repeat these diagnostics.

Add shared VGA candidate resource port manifest and ET4000AX extension
(20/24 explicit ports, no blanket LPT claims), Win3.1 startup resource
gate and ordinal constants for the 14 public VDD services. Early
global+system bitmap preflight, assign A0..BF as one 32-page region,
fresh readback, then Device_Init recheck and page/port hooks. Hard
failure with exact partial counts, no retry or unhook, no authority
inferred. Only host mocks supply identity and VMM services; no
reserved-ID VxD built and no physical memory/port operations. Candidate
port alias/bus setup completeness and actual DDB attestation not
yet implemented. See docs/v0247-vdd-resources.md for references,
sequencing, limitations and actual next steps. Preserve shared owner,
mapping, image and Win16 adapter contracts. Next native resource
shims, scheduler and producer fences, service/message/3GR path.
No new native test or installation; no S3 OEM work, no VESA.

Validation: full make test-all exit 0 (341 PASS lines), focused
C89 strict build and ASan/UBSan pass; 32-bit freestanding compiler
header syntax check passed after avoiding missing 32-bit libc.
Master native plan 149 jobs; actual Watcom not invoked.
