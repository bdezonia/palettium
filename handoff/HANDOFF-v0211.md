# v0211 — complete same-mode context native qualifier

Read docs/v0211-context-qualification.md. PALVCTX CONTEXT uses the
actual v0210 common VGA/ET4K composite and v0203 owner manager
under a standalone DOS harness. A/B/A/B then release, distinct
mode-12 register/palette/pattern/scratch/phase/blank states, ET
unequal bank selectors, independently verified completed DAC/AC,
raw latches/full plane memory, exact pattern capture and recovery.
Pattern-backed synthetic stores avoid allocating >1MiB in DOS.
Host workflow covers four capacities/boards x two DAC commit
models, refusal and failure paths. No runtime or renderer changes.

Native build/run: sh dos/build-vctx.sh; copy newly built executable
to disposable bare DOS 86Box, run PALVCTX CONTEXT 256 on IBM VGA,
then PALVCTX CONTEXT ET4K 1024 on actual 1MiB ET4000AX (or configured
256/512). Preserve reports separately. Expect 4/4, release PASS,
text restored, exit 0. No repeating ACCESS, native plane or Windows
tests. Native qualification pending; no Watcom/emulator available
here. PALPROBE native build/boot still independently pending.

Continue after evidence. Next qualify admitted cross-mode transitions
and resolve actual VGA guest write effects/scratch provenance for
a VMM-backed owner integration. Keep original resources default,
portable C89 and shared raster untouched, S3Accel=0 in Enhanced
mode. Do not resume S3 OEM VDD acceleration debugging, no VESA.

Validation: full make -f makefiles/Makefile test-all exit 0,
257 PASS lines. Focused ASan/UBSan IBM VGA and buffered ET4K
1MiB CONTEXT passed (leak check disabled). Native-path host C89
syntax and shell syntax passed; no actual DOS compiler here.
