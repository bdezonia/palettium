# v0216 — explicit location profiles and latch provenance

Read docs/v0216-address-provenance.md. Both native v0215 MEMORY
reports pass 68/68 writes, 260/260 reads, both address observations,
text recovery, exit 0. v0214 mode 3 discrepancy closed. Both
odd/even samples use aligned rows, IBM chain4 aligned and ET4K
chain4 packed. IBM odd/even/chain4 and ET4K odd/even latch dump
all zero (not sufficient to identify latch update behavior).
ET4K chain4 final latch dump matches row.

New candidate PAL_VgaMemLocation API with explicit packing profile;
NOT the existing resolved latch-aware PAL_VgaMemAddress. No new
virtual memory mode enabled. Native ADDR mode uses independent
whole-VRAM unique canonical row tags and two prior latch tags,
control transitions without reads, 28 byte location cases and 56
latch samples, final whole-store alias check. Native measurements
needed before choosing latch policy for each profile. Host covers
retention, same row, different row, wrong profile refusal.

Build sh dos/build-vctx.sh. On disposable real-DOS VMs use
PALVCTX ADDR 256 (IBM), PALVCTX ADDR ET4K 1024 (ET4K 1 MiB).
Save reports separately, even if location failure. No MEMORY or
CROSS repeat. Full VRAM overwritten; initial visible text and
cursor restored, no Windows DOS box.

Next: qualify resolved read/latch routing with evidence; then
per-VM port/register shadow and public VMM access adapter.
Original resources default, reusable C89, no VESA, no S3 OEM
acceleration debugging. PALPROBE native loader pending.

Host validation: full test-all exit 0, 269 PASS lines. Shared
candidate location arithmetic exhaustive over both apertures;
separate tagged-row mocks include retention, same-row and
different-row latches. ASan/UBSan for scalar suite and both
ADDR reference layouts exit 0 (leak detection disabled).
C89 native-branch host syntax with DOS stubs and shell syntax
passed. Watcom/native ADDR execution not available here.
