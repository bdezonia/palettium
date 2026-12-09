# v0212 — narrow native cross-mode qualification

Read docs/v0212-cross-mode-qualification.md. Native v0211 evidence:
IBM 256KiB and ET4K 1MiB 4/4 each, release PASS, text recovery
and exit 0. Reports preserved unchanged in handoff/evidence.
ET bank 32/23, KEY calls 10. v0207 already showed matching
inventoried ET extension fields within each VRAM capacity for
03/12/13/2E or 2F. Do not repeat that survey.

PALVCTX CROSS prepares actual BIOS 03 and 13 images then uses
the shared ownership transaction to switch A/B/A/B directly,
with independent base register checks in addition to previous
full physical planes, latch and AC/DAC tests. ET additionally
requires equal inventories before the first switch and read-only
preflight before base timing replay, retaining post-reset guard.
No arbitrary timings, no extension config writes. No production
changes. Native test: sh dos/build-vctx.sh; in disposable standalone
DOS IBM run PALVCTX CROSS 256; ET4000AX 1MiB PALVCTX CROSS ET4K 1024
(or actual configured capacity). Preserve both PALVCTX.TXT files.
Native qualification pending, no Watcom/emulator locally.
No repeat CONTEXT/ACCESS/Windows tests.

Next exact VGA guest write-effect resolution and VMM integration,
PALPROBE loader pending. No S3 OEM acceleration work, no VESA,
preserve shared C89 architecture and original resource default.

Validation: full host test-all exit 0, 258 PASS lines. ASan/UBSan
IBM CROSS and buffered ET4K 1MiB CROSS exit 0 (leak check disabled).
Native-path host C89 syntax and shell syntax passed.
