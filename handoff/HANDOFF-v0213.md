# v0213 — shared guest video memory foundation

Read docs/v0213-guest-memory.md. v0212 IBM CROSS native passed
4/4, release and text recovery. ET4000AX supplied v0212 CONTEXT
instead of CROSS; clean same-mode report, not cross-mode validation.
Both original reports preserved. Requested only ET4K CROSS 1024
on actual 1MiB VM, no duplicate tests; continue independent code.

New vga_memory.[ch]: original C89 resolved byte read/write
pipeline, all four write modes and both read modes, precise
known/affected-plane effects, unknown-latch and scratch
invalidation, bounded sequential A000 decoder, private saved
image read/write without physical I/O. et4k_memory.[ch] shares
the same pipeline and decodes authoritative independent banks,
rejects nonsegmented or invalid capacity/mapping. Chain4,
odd/even and other aperture address decoding NOT qualified;
do not pretend the sequential decoder covers them.

Host standalone test has 131072 known-latch cases plus 131072
unknown-latch cases vs scalar oracle; 256 compare/care cases,
bounded address and ET bank selection, scratch and private
store faults. Real RG_VideoOwner/composite host regression
confirms background virtual modifications (including latches
and scratch) survive restored ownership, and faults revoke
saved permission without disrupting current physical owner.
No new native executable or production driver change.

Next controlled physical pipeline/CPU address mapping qualifier,
then per-VM port state and public VMM access trapping/mapping.
PALPROBE native loader still pending. Preserve C89, original
resources default, no VESA, no S3 OEM acceleration debugging.

Validation: full test-all exit 0, 265 PASS lines. Both focused
standalone and owner integration ASan/UBSan regressions exit 0
(leak detection disabled). No Watcom/native pipeline run yet.
