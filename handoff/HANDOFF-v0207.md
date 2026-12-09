# v0207 — shared banked physical planes and ET4000AX qualifier

User supplied successful IBM VGA PALVCTX v0206 report: 03/12/13h,
all 262144 bytes and latches, mode-12 register replay, text recovery,
exit 0. Evidence included. User explicitly wants continued progress,
not pauses after reporting a test. Read docs/v0207-et4k-plane-context.md.
Shared VGA plane engine now generalized with optional verified bank
callbacks, full-plane scratch offsets, exact capacity and all-plane
post-write verification. Base APIs remain wrappers using one unbanked
window. Small ET4000AX adapter selects/retains 3CD, rejects CR36
linear/TLI mapping, requires known capacity and KEY; no extension
config writes. Updated PALVCTX native qualifier accepts explicit
ET4K + capacity (256/512/1024) and logs inventory for modes 03/12/13
and 2F or 2E depending on capacity. Test only on disposable actual
ET4000AX standalone DOS (not W32/S3/Windows). Destructive to other
video memory; restores active text/cursor. Build sh dos/build-vctx.sh;
run PALVCTX ET4K 512 or matching installed capacity, send
PALVCTX.TXT. No need to repeat IBM or Windows tests now.
Native ET4000AX / new build pending; base v0206 was native-qualified.
Continue with extension register replay constraints and virtual
access/shadow policy; no S3 OEM debugging, no VESA; PALPROBE.386
native Watcom link/Enhanced load separately pending.

Validation: make test-all exit 0 with 249 PASS report lines; strict
C89/pedantic shared plane and diagnostic workflows (base 15 scenarios,
ET4K three capacities plus linear mapping and plane bank alias faults).
Shared plane engine/ET adapter ASan+UBSan pass, leak detection disabled.
Native-source syntax with DOS headers stubbed and shell syntax check.
No Watcom runtime available here. Reports included.
