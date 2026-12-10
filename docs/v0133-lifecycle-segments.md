# v0133: Win16 cold lifecycle code placement

## Motivation

The native v0131 map has 64,403 bytes in primary `_TEXT` (1,133 free),
6,547 bytes in secondary code and 24,412 in DGROUP. The user reports a
segment overflow when linking v0132. Exact overflow size was not supplied.
Retain the v0132 packed fills and mixed monochrome/color row changes.

## Design

In traced 16-bit Watcom builds only, place `pal_win16_install_ready`,
`pal_win16_activate`, `pal_cold_enable` and `pal_cold_disable` in
`PALINIT_TEXT`, with explicit far calls. Enable and Disable retain their
original exported FAR PASCAL signatures and primary-segment wrappers.
This is an adapter-only change: no shared source, storage layouts, DDI
ordinals, hardware callbacks, IRQ/compositor functions or VDD policies change.

Far gateways in primary `_TEXT` call existing near planner, port,
transaction, gate, unbind, stop and repaint functions. The near publication
callback and by-value ET4K_Port copy stay inside the primary gateway.
The existing far diagnostic log/token gateways are reused. Variable-width
long shifts for gate logging remain in primary code. Untraced/host builds
use ordinary calls. Preserve the compact memory model and current resident
NE audits. The map audit now requires nonempty PALINIT_TEXT outside primary
for traced builds, and checks physical extents whether it shares the secondary
segment or occupies a separate one. All code remains resident in the unified
build; no discardable initialization code.

## Validation

Full host `make -f makefiles/Makefile test-all`: 150 PASS messages, including
actual unified gate/activate/Disable with mocked services and new map cases.
Host tests do not validate actual 16-bit far calls or compiler-generated
helpers. Native Watcom link, segment headroom and lifecycle/runtime remain
unverified. The exact v0132 overflow was not supplied, so recovery of enough
space is not guaranteed. No runtime speed claim for this placement-only patch.

## Native test

Apply over v0132, verify checksums, run host tests and complete native build.
Use the same Enhanced configuration with optional rendering traces off.
Confirm `PALETTIUM BUILD v0133`, successful startup, lasso/rectangle selection,
ordinary drawing and clean shutdown. Send map and boot log. If still unable
to link, send exact WLINK error and overflow amount. Keep last native-tested
v0131 driver/source as fallback. v0132 mask performance and missing outline
remain pending native validation.

## Native follow-up (December 2, 2026)

Native link and Enhanced startup/shutdown passed. `_TEXT` 63613 bytes
(1923 free), secondary 8957 bytes, DGROUP 24434; KERNEL-only imports.
Build marker v0133 verified. Lasso selection and placement now usable,
actual dragged pixels still lag behind cursor. Microsoft VGA comparison
shows no maintained dashed outline either; drag responsiveness remains
a future performance target. See the final v0133 validation section and
current handoff. Historical pending-validation statements above are
superseded.
