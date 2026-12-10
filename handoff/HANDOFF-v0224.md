# v0224 — VM lifecycle and handle association

Read docs/v0224-vm-lifecycle.md. Source restored from v0221 by
applying verified v0222 and v0223 archives after environment
restart. No earlier work lost. This incremental release is atop
v0223; v0222 native qualifications unchanged.

New common/rg_video_vm.c and include/rg_video_vm.h implement
caller-owned registry of opaque 32-bit handle/generation pairs
and existing RG_VideoContext owner slots. No dynamic allocations,
fixed VM count, chipset or OS dependencies. Separate system VM,
create/publish/ready, suspend/resume, stop/destroy, explicit
physical select. No generation wrap. Terminal snapshots retained
for read-only presentation, never guest events. Owner fault on
failed capture leaves stopped/suspended entry in that state,
no stale grant or fabricated image. Platform must serialize all
events, enforce real mapping fences, cancel async callbacks and
unbind dispatcher before destroy; registry is logical policy.

Actual IBM/ET4K mock owner/dispatcher integration includes partial
DAC triplet across suspension and physical switch, terminal capture,
stale deferred token and recycled binding. Standalone lifecycle
fault/reentrancy/identity tests. Full host test-all 282 PASS lines,
exit zero; ASan/UBSan both focused suites PASS (leak detection
disabled). No native Watcom/Windows test or binary change.

Research of Win3.1 public ABI recorded in docs/v0224-vm-lifecycle.md,
including system VM special lifecycle, focus vs display ownership,
termination without guaranteed normal notification, width flags,
page-hook reexecution, millisecond clock limitation and grabber
entry route. Next v0225 host-test Win3.1 I/O decode and adapter
routing using registry plus production VGA dispatcher; no native
hook until ABI and loader verified. PALPROBE native loader pending.
No VESA, no KEY generalization, no S3 OEM acceleration debugging.
