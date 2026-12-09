# v0217 — routed guest memory and owner gate

Read docs/v0217-routed-guest-memory.md. Both native v0216 ADDR
reports pass 28/28 locations, all six controls and complete
tag scans, text recovery, exit 0. Both odd/even and IBM
chain4 loaded latches from original CPU offset, independently
of aligned byte row. ET4K chain4 used packed row for both.
All 56 latch observations per board have valid tags, no
prior retention. Original reports preserved.

New PAL_VgaCpuRoute resolves separate byte/latch addresses;
mode-0 routed private read publishes all latches and return
byte only after successful storage reads. Model ordinary
replacement chained writes; refuse read mode 1 and advanced
chained write operations pending qualification. Bank-zero
ET4K routed wrapper only. Chained post-write latch retention
remains to verify (ordinary write location already validated).

New vga_guest_memory.[ch] OS-neutral owner-gated saved-image
byte service with pure board decoder. Checks virtual permission
on every operation, separates unsupported/denied/fault and
automatically revokes saved permission after backing failure.
Actual owner manager/composite regression confirms routed and
sequential accesses never touch physical hardware until grant.

No new DOS utility/native build needed at this checkpoint;
PALVCTX remains v0216. Next per-VM indexed port state and
guest access integration, batch native qualification then
public VMM integration. Reusable C89, original resources
default, no VESA, no OEM S3 acceleration debugging. PALPROBE
native loader pending.

Host validation: full test-all exit 0, 271 PASS lines.
ASan/UBSan for scalar memory and actual owner integration exit 0
(leak detection disabled). No native build or change to the DOS
diagnostic requested.
