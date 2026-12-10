# v0223 — qualified per-VM dispatch

Read docs/v0223-guest-vm-dispatch.md. This patch is atop v0222.
Qualified native IBM VGA 256KiB and ET4000AX 1MiB profiles
unchanged. No new DOS or Windows binaries, no native test required.

New vga_guest_vm.[ch] binds one private owner slot/image to
port/memory/clock dispatch; decode now production C89 instead
of the qualified test fixture. et4k_guest_vm.[ch] keeps ET
mapping and extension decisions out of generic code and uses
existing ET port checks for memory also. Widths: byte IN/OUT,
known atomic indexed word OUT; byte memory only. Unsupported
events unconsumed. No physical fallback. Caller serializes,
owns storage identity and unbinds before reuse. Clock rebase
takes explicit raster shape/phase and rational rate N/D up
to 65535, preserves fractional ticks, advances by caller
elapsed intervals using modular arithmetic (no 64-bit type).
RG_VideoContext.snapshot_serial changes on successful capture
and explicit saved-state update. Forces timing rebase after
snapshot replacement even if physical ownership wasn't
observed by the guest dispatcher.

Regression: test-all exit zero, 278 PASS lines; strict-C89
focused dispatcher suite passes with ASan/UBSan (leak detection
disabled due to prior sandbox ptrace limitation). Logs included.

Next: public Win3.1 VMM ABI review and platform-side lifecycle,
VM-handle association and mapping/trap policy. PALPROBE remains
the separate loader-only milestone, native verification pending.
Do not enable arbitrary I/O traps or mappings until ABI,
serialization and failure handling qualified. No S3 OEM
acceleration debugging, no VESA, no arbitrary KEY transitions.
