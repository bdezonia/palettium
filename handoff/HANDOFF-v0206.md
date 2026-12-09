# v0206 — PALVCTX physical VGA context qualification

User requested continue. Read docs/v0206-vctx-dos.md for scope and
exact native test instructions. Adds standalone DOS PALVCTX.EXE source
and build script using unchanged v0204/v0205 context primitives.
Controlled known-pattern, four-plane 256KiB test of initial BIOS 03h,
12h, 13h CPU mappings with separately implemented reference seed,
physical latch oracle, all-byte physical comparison, mapping restore
checks and mode-12 same-mode register replay. No allocation of a full
DOS memory image; synthetic deterministic backing, 1025-byte workspace.
Returns to ordinary color text and checks saved active text/cursor.
Not a complete VM snapshot; destructive to other VRAM contents.
Strict host C89 orchestration/fault tests only. No Watcom or 86Box
available here; native result pending.

Next native task: on a disposable base VGA 256KiB VM (not ET4000/S3,
not Windows), build with sh dos/build-vctx.sh, run PALVCTX 256 from
80x25 color text page 0, supply PALVCTX.TXT or build error. No routine
Windows DRV rebuild or Standard-mode test. v0202 PALPROBE native
link/Enhanced boot remains independently pending. Keep S3Accel=0;
defer OEM S3 acceleration, no VESA. Continue with ET4000AX extended
mapping inventory and chipset-neutral virtualization policy while
waiting for native evidence; do not claim native latch behavior yet.

Validation: complete make test-all exit 0, 247 PASS report lines;
PALVCTX strict C89/pedantic host build and 15 workflow scenarios
(one success and 14 refusals/faults), shell syntax check. Native
branch host syntax check with DOS headers stubbed; no native ABI
claim. Full regression log in handoff/evidence/v0206-host-test-all.log.
