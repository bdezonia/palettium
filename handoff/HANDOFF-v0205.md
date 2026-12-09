# v0205 — full base-VGA plane memory, explicit latch experiment

Read docs/v0205-vga-planes.md. User requested continue; no native
PALPROBE result yet. Common four-plane A000 sequential transfer with
status-returning backing/aperture callbacks, complete raw 256KiB
plane-major image, verifies temporary mapping and all restored bytes,
restores original mapping/indexes. Optional latch preservation requires
authoritative four original bytes at selected scratch before any read;
write-mode-1 dump, early verified repair and final direct-write repair
without further latch-changing reads. Host simulation only; cannot
claim physical latch behavior/complete VM state. Memory-only mode
explicitly clobbers latches. ET4000AX larger planar mapping/states,
AC/DAC phases/BIOS/IRQ and VMM/grabber ABI still pending.
No changes to native DRV/VxD/renderer, no new native test required.
Next: separate DOS diagnostic to qualify real VGA plane/latch behavior
under controlled known scratch, ET4000AX extension inventory/replay and
virtual access phases. v0202 native probe build/boot still pending.
Keep S3Accel=0 and defer OEM S3 debugging/VESA.

Validation: host test-all exit 0, 246 PASS reports and five prior VxD
audit unit tests. New strict C89/pedantic plane tests passed ASan/UBSan
(leak detection disabled for ptrace-restricted shell). Independent
latch-aware simulation models write modes 0/1 and full reads, tests
complete physical bytes, re-mapping and failure cleanup. No native
execution, no native state-preservation claim.
