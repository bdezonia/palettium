# Palettium v0173 — direct plane rows, cursor and brush spans

Read docs/v0173-plane-row-rop.md, HANDOFF-v0170.md, HANDOFF-v0167.md,
HANDOFF-v0165.md, HANDOFF-v0162.md, HANDOFF-v0159.md, VALIDATION.md.
Native v0170 confirmed user-visible functionality; cached group icons
not a driver problem. Thick brush strokes and dragging remain slow.
PALLOG v0170: 3788 scanlines, 2471 BitBlt, 2078 screen Pixel writes,
1879 cursor shows. No point failures. v0171 paired optional plane row
storage callbacks + common ROP kernel including shifted mono masks and
overlap, v0172 direct cursor masks on those rows with raw saved-under,
v0173 shared patterned/solid non-COPY scanline acceleration. Hardware
storage adapters only; no parallel 16/256-color GDI engines. Preserve
INDEX8, native mode gates, 8 KiB code reserve and KERNEL-only imports.
Native v0173 timing and Watcom link pending; no routine map requested.

Host regression: 219 PASS reports, ASan/UBSan staged planar and VGA
mock passes, independent shifted overlap, wide scanline and cursor
checks. Native speed improvement must be measured in 86Box.
