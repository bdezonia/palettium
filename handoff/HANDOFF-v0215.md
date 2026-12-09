# v0215 — shared VGA mode 3 correction

Read docs/v0215-mode3-function-select.md. Actual IBM and ET4K
v0214 reports both pass modes 0–2 and fail mode 3 OR, variant 1,
plane 0, expected 90 actual 9A. Text restored, exit 1. Neither
reaches any read or addressing tests. Archive both original reports.

IBM technical reference confirms logical function applies in
mode 3, contrary to original v0213 model. Correct shared datapath
and independent scalar/mock oracles, add fixed direct vectors and
four full-mask physical mode 3 cases. Diagnostic can continue to
separately reinitialized read/odd-even/chain4 phases after a
write failure; failures still return nonzero. No new decoder
until native placement/latch evidence is available.

Native: sh dos/build-vctx.sh; copy fresh executable into each
confirmed disposable DOS VM, PALVCTX MEMORY 256 and PALVCTX
MEMORY ET4K 1024 respectively, save reports. Expected 68/68
writes, 260/260 reads, 2/2 address observations. No CROSS rerun.
No Windows DOS boxes. Destructive offscreen VRAM scans.

Next: derive the address decode if evidence supports it,
then per-VM port state and public VMM integration. Keep original
resources default, reusable C89, no VESA, S3 OEM acceleration
deferred. PALPROBE native loader still pending.

Host validation: full test-all exit 0 (267 PASS lines). Independent
scalar oracle (131072 known + unknown-latch cases), fixed mode-3
vectors, mock old-mode-3 regression and phase continuation pass.
ASan/UBSan for scalar suite and both selected MEMORY host layouts
exit 0 (leak detection disabled). C89 native-branch host syntax
with DOS stubs and shell syntax passed. Watcom/native run pending.
