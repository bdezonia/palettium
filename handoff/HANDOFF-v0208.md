# v0208 — tracked hidden AC/DAC phase, extension restore boundary

User provided all three ET4000AX v0207 PALVCTX logs: 12/12 PASS,
256/512/1024 KiB, all full captures/restores, all physical latches
matched, all text restored, exit 0. Preserve exact native reports.
CR32-37=28,00,08,00,43,0E (256/512) or last 0F (1024);
SR06-07=00,FC, AC16=00, bank=00 across each set of four modes.
No native extension replay performed. CR37 not capacity detection.

Read docs/v0208-hidden-video-access.md. New shared C89 vga_access
per-client hidden AC phase/index/PAS, color/mono status, DAC direction,
cursor/component and incomplete write prefix tracking. Observer is
not a port emulator, requires complete accepted byte traffic; explicit
invalidation/reestablishment of known fields. Capture keeps guest
shadow separate from internal normalization, replay restores phase
after blanked register/palette/memory restoration. Native qualification
pending; tests model immediate vs full RGB commit. ET4K inventory
checks selectors and guarded saved bank replay only if extension
configuration identical; no bulk extension config/clock writes.
No DRV/VxD or renderer changes. Native test not requested this
host-only milestone. Next implement a standalone partial-transaction
continuation test (native), then composite ownership/scratch tracking
and VMM trap integration. User expects continue after evidence without
an extra prompt. v0202 PALPROBE native check remains pending.
No OEM S3 workaround or VESA; S3Accel=0.

Validation: strict C89/pedantic host test-all exit 0, 252 PASS report
lines. 48 immediate/buffered AC/DAC continuation combinations;
invalid/unknown state, dropped selector and bank writes, wrong DAC
direction/contents and unblanked replay faults. ASan/UBSan passed
for video-register/access tests (leak detection disabled). New code
not compiled with native Watcom or run in 86Box yet.
