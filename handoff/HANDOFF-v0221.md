# v0221 — consolidated native hardware qualification

Read docs/v0221-native-qualification.md. PALVCTX QUAL is the
single grouped native diagnostic for DAC partial commit, 19
sampled register preservation cases, bounded status reads
(blank/unblank + bit7 complement), eight routed write-latch
provenance cases, and ET4K KEY observation via reversible AC16
palette-bypass bit. All cases start from checked BIOS modes.
Separate measurement vs control/restore failure. No production
model changes, no arbitrary reserved bit or timing writes.

Native run required on disposable real-DOS 86Box snapshots:
    sh dos/build-vctx.sh
    PALVCTX QUAL 256
    PALVCTX QUAL ET4K 1024
Return separate PALVCTX.TXT files (v0221 header). Actual
ET4K capacity must match; use 256/512 if known. No Windows
driver builds or Standard/Enhanced tests. Native Watcom
not installed in host environment; C89 mock builds verified.

Reference AX datasheet specifies status bit7 inverse VR and
KEY enable. W32 disable sequence is candidate AX behavior;
no production assumptions until observed. KEY mono active
mode, exact replay and reset semantics still open.
Next: interpret reports, qualify shared model capabilities,
public VMM integration. PALPROBE native loader pending.
Preserve donor-independence, C89, no VESA or S3 OEM debugging.

Validation: full host test-all exited zero (276 PASS lines).
Focused ASan/UBSan QUAL cases exited zero (leak detection
unavailable under sandbox ptrace). Evidence logs included.
