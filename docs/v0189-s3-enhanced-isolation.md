# v0189 — S3 post-Enable isolation, no rendering changes

## Native evidence

OEM S3 Trio64/32 driver v1.42b22, 640x480x256:
the actual installer selected VDDS3764.386, S3911GRB.3GR,
VGACOLOR.2GR. The OEM SYSTEM.INI is preserved under evidence.
User used the prior Palettium/VGA-derived INI with OEM entries.

Both logs identify v0188. Standard (flags 0419h) works in
general; user noted possible mouse issues, not characterized.
Enable1/0 OK, legacy mailbox, 66 accepted cursor shapes, zero
rejects and mask mismatches, normal BIOS 12h restore.

Enhanced (flags 0C29h) hangs at black screen with blinking
cursor; one unsuccessful boot reportedly showed EMM386 trouble
(possibly error 06, exact text unknown). The supplied trace
reaches Enable1 OK, S3 ENH PROFILE GATE OK, VDD selector 003Bh,
original Trio64/capacity OK, BIOS mode 69h verified, host
palette OK, PDEVICE published, Enable0 RETURN=0001. There is
no later marker, but v0188 S3 forced RenderTrace off, so the
absence of DDI events is not proof of a pre-drawing failure.
No engine, hook, or assisted switching was active. This proves
successful driver activation, not a working Enhanced desktop.

## Diagnostic change

Reuse the unified ET4000 runtime profile option reader in
S3, retaining default behavior (legacy mailbox in Standard,
386 mailbox in Enhanced, timer and scan batch on, rendering
diagnostics off; S3 draw-color tracing remains off). Profile
options read only for allowed routes, before activation.
S3 now honors RenderTrace, HangTrace, CursorTimer,
CursorScanBatch and the other existing optional task traces.
No file I/O is added in cursor interrupt callbacks. No
acceleration, VDD API calls or chipset changes. Existing
host unified route tests plus actual S3 profile reader test
verify defaults and diagnostic overrides.

## Next native test — Enhanced only

Use clone/snapshot. Ensure the same installed OEM S3 driver
can boot Enhanced with its original installer INI if not
already proven. Since the failed Palettium boot used an edited
VGA-derived INI, one control using the exact OEM INI is valuable:
copy it temporarily, change only [boot] display.drv and add
the Palettium keys; keep OEM files and settings intact.

Build:
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64

Install v0189 PS3T6431.DRV. Keep the existing exact S3 VDD
and grabbers, VRAMKiB=4096, S3TrialEnable=7641,
S3EnhancedStartup=7642, S3Accel=0. In [Palettium] add:
    RenderTrace=1
    HangTrace=0
    CursorMailbox386=1
    CursorTimer=1
    CursorScanBatch=1

Clear old PALLOG.TXT, WIN /3, send log if it hangs (save it
under a distinct name). If the desktop works, report that.
If it still hangs, repeat with only CursorMailbox386=0
changed. This isolates 386 mailbox from other cursor work.
If needed later, CursorTimer=0 isolates timer compositing
but leaves task-side cursor work; it is not a full cursor
disable or a usable permanent configuration. HangTrace=1
is heavier unbounded diagnostic I/O; only if requested later.
No Standard retest, no DOS boxes, no routine map. If EMM386
complaint repeats, record its exact wording and error code.

Host test-all 229 PASS reports, including actual S3 profile gate,
diagnostic defaults, overrides and refusal isolation, ET4000
unified tests, S3 C89 syntax and host source-selection link.
Native Watcom build and next Enhanced trial pending.
