# v0218 — shared private VGA port state

Read docs/v0218-guest-port-state.md. New vga_guest_ports.[ch]
consumes supported byte I/O on existing PAL_VgaRegisterState and
PAL_VgaAccessState, with no duplicated guest state. Includes
atomic known indexed word OUT, register masks, cursor/start,
AC index/PAS/phase, explicit synthetic status provider and
six-bit DAC component/triplet commit policy. Unknown policy
refuses DAC data writes. No native policy assigned yet.

Timing changes, reset, unmodeled extensions (including ET4K
3CD/KEY), feature/IRQ, PEL mask writes and other unsupported
events refuse without mutation. Same ownership gate as memory,
checks hidden-phase coherence and revokes invalid private images.
Both real owner integration tests now use guest ports to change
memory routing; restore private DAC/AC prefixes and complete them
after grant. No new DOS utility, no native retest needed.

Next: qualified ET extension bank/KEY port boundary, guest timing
provider, batch native port/latch qualification, public VMM
integration. Preserve C89, donor-independent resources, no VESA,
no S3 OEM acceleration debugging. PALPROBE native loader pending.

Validation: full host regression suite exited successfully (272 PASS
lines); address/undefined-behavior sanitizer run of video-register
and owner integration tests also exited successfully. Logs are in
handoff/evidence/v0218-host-{test-all,sanitizer}.log.
