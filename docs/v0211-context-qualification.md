# v0211 — Standalone composite ownership qualification

v0210 composed the native-qualified subroutines into the shared
PAL_VgaContextIo / PAL_VgaContextImage transaction and integrated
it with the portable owner manager in host tests. v0211 adds a
standalone DOS test of the same implementation. No changes to the
shared context engine or the Windows display driver.

## Native test

Build once from repository root with Open Watcom:

    sh dos/build-vctx.sh

Copy build/dos/PALVCTX.EXE to a disposable, confirmed standalone
86Box DOS VM (never a Windows DOS session or bare metal of unknown
type). Start with ordinary mode 03, 80x25, active page zero. The
test overwrites all installed video RAM; the argument is an explicit
board/capacity contract, not detection.

    PALVCTX CONTEXT 256
    PALVCTX CONTEXT ET4K 1024

Run the first on IBM VGA 256 KiB and the second on ET4000AX with
actual 1024 KiB. Alternatively ET4K 256 or 512 if that is the
configured capacity. Preserve each overwritten PALVCTX.TXT report
under distinct names. Verify the build marker v0211. Expect four
PASS: context switch lines, Context switches passed=4/4; release=PASS,
Text restored=03 page 0, Result exit code=0. A may temporarily have
SR1 screen-on while B is blank; the screen can remain dark because
AC palette address source is not enabled. Full memory transfer and
verification take longer than ACCESS. Wait for the text prompt.
There is no need to repeat ACCESS, earlier plane tests, or Windows
driver tests. On failure stop and preserve the report; text recovery
is attempted even after a failed transaction.

## Coverage

Both synthetic clients are prepared in the SAME ordinary VGA
BIOS mode 12h and have distinct plane-major byte patterns, scratch
addresses, latches, GC bit masks, palette values and AC/DAC prefix.
A has SR1 bit 5 clear and one pending DAC write component; B has
SR1 bit 5 set and two consumed DAC read components. Both have
pending AC data. ET4K 1MiB A/B bank bytes are 32/23; 512KiB are
10/01; 256KiB both zero.

Since two full video images won't fit DOS conventional memory,
use independent deterministic stores: capture verifies every byte
and exact sequential coverage against its client's pattern; restore
regenerates only from fully captured, verified patterns. This is an
oracle-backed diagnostic, NOT an arbitrary guest memory storage
implementation. The v0210 host test uses real mutable memory backing.
No DOS file transfers occur within the ownership transaction.

Prepare two snapshots, then grant A, B, A, B through the real
RG_VideoOwner callbacks. Verify revoked physical/virtual grants
during callbacks. At each grant independently check the original
clock bit, mapping/selectors and bank, scratch provenance, continue
the DAC/AC transaction without resetting either phase, check the
entire palette and base AC set, then dump latches before the first
aperture read and check every byte of all planes. The reference
oracle repairs its own temporary location and does not overwrite
the test image; re-arm access prefix and reload latches from known
memory before recapture, without a DOS call between prefix and
switch. Finally release B, verifying both images become virtually
accessible and hardware is idle. Restore ordinary text and cursor.

Same-mode, deterministic synthetic guests only. Does not qualify
cross-mode timing replay, arbitrary guest scratch resolution, VMM
traps, memory mapping, grabber or Windows driver ownership. KEY
reacquisition is a test-only explicit sequence followed by checked
extension inventory and bank operations, not auto-detection.

Host model tests IBM plus ET4K at 256/512/1024 KiB in both immediate
and buffered DAC commit modes, four grants plus release each.
Refusal/mismatch tests include Windows/BIOS refusal, alias and
latch capture failures, unsupported linear mapping, dropped bank,
changed extension, final clock failure and incorrect AC phase.
Previous plane/ACCESS tests remain unchanged in coverage.

Validation: full host test-all exit 0 (257 PASS lines); ASan/UBSan
IBM and buffered ET4K 1MiB CONTEXT passed. Native-path C89 syntax
check using DOS stubs and shell syntax check passed. Actual Watcom
and 86Box native qualification remain pending.
