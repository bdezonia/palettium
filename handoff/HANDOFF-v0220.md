# v0220 — per-VM virtual raster status

See docs/v0220-virtual-vga-timing.md. New vga_timing.[ch]
normalizes qualified profiles; ordinary baseline VGA CRTC
decoder handles totals/overflow/vertical retrace comparator.
Explicit scheduler elapsed character clocks, per-VM phase,
pure status callback returning bits 0/3. No read-count time
advancement, hardware I/O, IRQ, diagnostic mux, arbitrary
timing programming, or clock-frequency guess.

PAL_VgaPortModel.status now receives exact saved register
image. Timing callback rejects cross-VM bindings. Existing
guest port path owns active alias and AC reset semantics.
Caller must rebase/invalidate on changed mode or repurposed
storage, choose timing policy and convert OS clock with
sufficient granularity. Physical raster phase not restored.

Tests every position in three profiles, malformed profiles,
phase wrap and long advances, independent timing VM objects,
actual IBM/ET4K grant and status reads with no hardware I/O.
Baseline decode caller must attest no extended timing; ET4K
adapter may supply a separately qualified normalized profile.

Next: batch native qualification, including timing behavior,
DAC component/triplet commit, reserved bits, routed post-write
latch retention, ET KEY lifecycle; then Windows public VMM
integration. PALPROBE native loader pending. PALVCTX unchanged,
no new native test requested. C89, no VESA, no OEM S3 workaround.

Validation: full host test-all exited zero (275 PASS lines).
Focused ASan/UBSan exited zero (detect_leaks=0; leak detection
unavailable under sandbox ptrace). Evidence logs included.
