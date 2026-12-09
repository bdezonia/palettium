# v0214 — native memory qualification instrument

Read docs/v0214-memory-qualification.md. The actual uploaded ET4K
v0212 CROSS report is now accepted and archived; IBM and ET4K both
passed four 03/13 direct ownership switches, release and text recovery.
Equal ET extension inventory, unequal banks 32/23. No need to repeat.

New PALVCTX MEMORY suite measures physical write/read results versus
the v0213 shared C89 pipeline and observes actual canonical plane
addresses and latches for text odd/even and chain4 BIOS layouts.
64 writes, 260 reads, two empirical address observations. Tests use
whole-plane scans for unique markers; no new production decoder.
Host supports two distinct hypothetical address organizations and
injects failures. Native results required before deriving formulas.

Build: sh dos/build-vctx.sh. On disposable real DOS VMs, run
PALVCTX MEMORY 256 (IBM VGA) and PALVCTX MEMORY ET4K 1024 (ET4K
1 MiB). Save reports separately. No Windows DOS boxes. May blank
the screen while scanning; destructive offscreen VRAM test.
Host suite and native-path host syntax check are not native
Watcom or hardware evidence.

Next: derive shared CPU aperture address decode from measured
evidence, qualify more representative boundaries as needed, continue
per-VM port and memory state, then public VMM integration. Do not
resume OEM S3 acceleration debugging. Original display resources
default, C89, no VESA or unnecessary chipset-specific workarounds.
PALPROBE native loader remains pending.

Validation: full test-all exit 0, 266 PASS lines; final reserved-bit
preservation refinement reran entire PALVCTX host orchestration
successfully. ASan/UBSan (IBM compressed and ET4K 1 MiB aligned
mock mappings; leak check disabled) exit 0. C89 native-path syntax
with DOS stubs and shell syntax passed. Native Watcom unavailable.
