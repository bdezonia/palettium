# v0195 — restore VDD registration-before-aperture startup contract

## Native report

v0194 crashes immediately after splash screen; user reports a possible
EMM386 error. No PALLOG was written. Driver stage and exact exception
are not known. The last boots with v0192/v0193 succeeded before DOS.

Source inspection identifies an actual ordering regression independent
of the precise crash site. v0194's pal_screen_backing_prepare both
allocated and seeded the framebuffer before private VDD service 0A.
It thus read all five video banks before the VDD had installed its
private GP-fault hook and retained the driver state. It also left
physical bank 4 selected at service 0A. The v0191–v0193 native-proven
startup order registered first, then performed the reversible bank
isolation test and selected bank zero, then captured at 0D. See the
observed OEM contract in docs/v0190-s3-oem-contract.md. This regression
is a plausible cause of the new crash, not a proven fault attribution
without a native exception address/log.

## Narrow correction

Split generic backing preparation (allocation only) from activation
(seed and install storage callbacks). Restore the complete known
startup sequence: allocation, service 0A, bank isolation smoke, initial
0D capture, then seed shadow and publish GDI. Initial shadow read now
visits high blocks first, ending in bank zero, without disturbing the
canonical captured bank on exit. The seed rejects stale ownership
epochs. A transition during seed aborts before publishing callbacks.
Add SHADOW SEED ENTER/FAIL/READY markers around this new stage.
Task-side replay requires a fully active shadow. Allocation, native
callback ABI, software renderer, palette deferral and foreground
replay remain as v0194. No new config or acceleration.

## Tests

Native bridge stand-in now rejects physical reads before registration
and initial 0D return, checks no premature storage redirection,
checks that failed registration/capture does not seed, verifies final
seed read at offset zero, and simulates interrupted seed.
Actual S3 bank integration checks allocation performs no aperture
access, stale activation epoch performs none, successful activation
ends in physical bank zero, and full background and replay tests
remain intact. Twelve lifecycle cases, full regression suite and S3
sanitizers pass. No native Watcom/86Box available here.

## Next native test

Apply v0195 over v0194, same build and unchanged INI; verify new DRV
copied into VM. First just boot. If boot works, proceed to full-screen
DOS DIR/EXIT; inspect without moving windows. If it crashes before
desktop again, do not repeat DOS testing; preserve exact error and
any log. v0192 is the last usable direct screen baseline, with
remaining first-128-KiB DOS-return corruption. No routine map request
or Standard retest.
