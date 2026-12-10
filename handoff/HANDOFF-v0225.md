# v0225 — Windows 3.1 VMM scalar I/O adapter

Read docs/v0225-win31-io-adapter.md. Incremental patch atop
v0224; v0222 native qualifications unchanged.

New windows/win31/vxd/pal_vmm_io.[ch] accepts native scalar
register arguments in a C89 envelope (not actual client frame).
Exact ECX 0/4/0Ch only, port in 16 bits; no string, width splitting,
instruction restart or implicit physical fallback. Mask OUT to
AL/AX; on handled IN merge AL into envelope EAX. Other outcomes
unchanged envelope. Resolve live handle synchronously through
registry, verify generation, dispatcher slot/owner/backing, fresh
private grant. NEEDS_PHYSICAL only identifies current logical
owner, unconsumed, not hardware permission. IMAGE_FAULT invalidates
saved snapshot. Native failure/continuation ABI is not assumed.
Never queue raw handle/trap or use Simulate_IO as blind fallback.

Focused actual owner/dispatcher IBM and ET4K tests exercise
65,533 refused low-word IOType patterns per board, high flags,
masked accumulator, atomic word refusal, wrong/stale bindings,
lifecycle, DAC prefix across physical restore, ET bank/KEY and
snapshot fault containment. Full test-all exit zero 283 PASS,
focused ASan/UBSan 19 PASS (leak detection disabled). Optional GCC
-m32 compile unavailable because multilib headers absent; no
native Watcom or Windows validation. No new native test requested.

Next: page/mapping and fault policy; distinguish private planar
byte emulation from true linear and physical mapping. Define
ordering of actual trap/mapping fences, recovery and non-handled
native outcomes before installing hooks. PALPROBE remains
separate static loader probe pending native qualification.
No VESA, arbitrary KEY or S3 OEM VDD acceleration debugging.
