# v0203 — portable video ownership

Read docs/v0203-video-ownership.md and earlier v0202 loader probe notes.
User asked to continue; no native result for PALPROBE.386 reported.
Advance host-testable independent work while keeping native smoke pending.
Added common/rg_video_owner.c and include/rg_video_owner.h, not linked
into any production driver or VxD. Context validity and exclusive physical
grant, callbacks for quiesce, capture, restore and optional reset recovery.
The adapter must serialize all operations and provide complete independent
images. No VDD, grabber, VGA register layout, OS calls or port I/O added.
No native driver rebuild/test required; retain v0200 DRV marker and
S3Accel=0. v0202 independent PALPROBE Watcom/Enhanced test still requested
when convenient; no implication that it passed. Next: verified VGA plus
ET4000AX physical context capture/restore interface and mock tests, and
public VMM diagnostics after probe passes. No OEM S3 debugging or VESA.

Validation: full host test-all exit 0, 240 PASS reports, prior five
v0202 LE test cases pass. New video-owner-test also passes GCC strict
C89/pedantic AddressSanitizer + UndefinedBehaviorSanitizer, with leak
checking disabled due to the execution environment's ptrace restriction
(no allocations in module or test). 30 three-context handoffs and
quiesce/capture/restore/reset fault injections. No native execution.
