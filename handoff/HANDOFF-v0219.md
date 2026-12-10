# v0219 — ET4000AX private bank-port adapter

See docs/v0219-et4k-guest-ports.md. New et4k_guest_ports.[ch]
dispatches base VGA to v0218 and qualified segmented bank byte
to existing ET4K_ExtRegisters. Validates actual adapter binding,
image ownership and inventory. Shares et4k_memory_bank_valid
with sequential memory decoder. Tests every selector byte at
256/512/1024 KiB and actual unequal-page owner grant.
No raw physical I/O during background access.

KEY/mode-control I/O remains explicitly unsupported: current
native context adapter reacquires KEY and cannot preserve
arbitrary lock or partial KEY state. Do not pretend these
transactions succeed. Documented qualification matrix for
consolidated native test. Nonzero chained bank accesses also
remain unsupported. Existing PALVCTX remains v0216 and accepted
native address evidence retained; no new VM test requested.

Next: shared virtual status timing provider, consolidated native
port/latch/KEY qualification, public VMM integration. PALPROBE
native loader pending. C89, donor-independent resources, no
VESA, no S3 OEM acceleration debugging.

Validation: full host test-all exited zero (273 PASS lines).
Focused ASan/UBSan run exited zero with detect_leaks=0 (sandbox
LeakSanitizer ptrace restriction; no leak check claimed).
Logs: handoff/evidence/v0219-host-{test-all,sanitizer}.log.
