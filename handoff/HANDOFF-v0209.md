# v0209 — PALVCTX ACCESS native continuation qualifier

Read docs/v0209-access-qualification.md. Builds on v0208 access
shadow and guarded extension bank replay, unchanged shared hardware
code. Adds PALVCTX ACCESS mode, same build script and DOS guard/text
recovery. 24 cases cross read/write, 0/1/2 components, AC phase,
PAS. Independently known palette entries 255/0 and AC register
values; capture, clobber, same-mode register restore, ET4K KEY
reenable/inventory-gated bank replay, hidden phase replay, actual
guest continuation without intervening phase reset. Full DAC/base AC
readback checks expected independent effects. Reports first failure
and extension inventory, restores ordinary active text/cursor.
Host workflow only; native build and run pending.

Native test: sh dos/build-vctx.sh. On disposable standalone DOS
IBM VGA 256KiB run PALVCTX ACCESS 256; then on reference ET4000AX
run PALVCTX ACCESS ET4K 512 (or actual configured 256/1024 capacity).
Save separate PALVCTX.TXT reports. No repeat full-plane tests or
Windows driver rebuild. No routine Standard/Enhanced tests, no
S3 OEM debugging, S3Accel=0, no VESA. v0202 PALPROBE native loader
check still independently pending. Next composite owner/scratch
tracking and VMM integration; continue after evidence without
another prompt.

Validation: host test-all exit 0, 253 PASS report lines. ACCESS
host workflow passes 192 continuation cases (four board/capacity
configurations x two DAC commit models x 24), plus argument/Windows/
BIOS refusal, AC/DAC continuation mismatch, dropped bank and changed
extension/unsupported mapping failure. New native branch host
syntax check using DOS stubs, shell syntax check, ASan/UBSan ACCESS
base and buffered ET4K512 passed (leak detection disabled). No
native Watcom/emulator available here.
