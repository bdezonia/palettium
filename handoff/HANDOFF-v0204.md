# v0204 — VGA/ET4000AX hardware context foundations

Read docs/v0204-video-registers.md. User asked continue, no v0202 native
probe result reported. Add normalized VGA base register/DAC capture and
verified replay, caller-owned scratch, ET4000AX read-only extension
inventory and full packed banked VRAM capture/restore with exact backing,
bank readback and post-all-writes verification. No actual full VM image:
latches, AC/DAC phases, planar/font/text memory, extension replay and
OS state remain explicit gaps. Existing DRV/VxD/renderer unchanged.
No native driver rebuild or new native test required. v0202 PALPROBE
Watcom link/Enhanced boot pending. S3Accel=0; no OEM S3 debugging/VESA.
Next: controlled 4-plane memory context, hidden state tracking/safe
latch technique, ET4000 per-mode vs board-specific extension inventory
and replay boundaries; VMM diagnostics after v0202 passes.

Validation: full host test-all exit 0, 243 PASS reports and prior five
VxD audit unit tests. New strict C89/pedantic test also passed ASan/UBSan
(leak detection disabled for ptrace-restricted shell). Mock covers
protected CRTC, AC/DAC phase and mono/color port protocol, all packed
capacity, stale bank cache, alias, write and storage failures.
No native execution or claim of complete hardware state.
