# v0289 — recalibrated native aperture failure

Read docs/v0289-inactive-vga-apertures.md. Actual v0288 fresh trace
75:00 green 15 red 02 and BOOTLOG(5).TXT (779 bytes) show display
initialization failure at owner-map admission, before physical map.
SYSTEM.INI was previously corrupted, now recovered. PAL*.TXT logs
are not expected in this lab. Preserve installed PALVDBG.386 name
and repaired SYSTEM.INI, no further renaming or setup adjustment.

An actual shared mismatch is corrected: qualified inactive VGA
subwindow pages return an empty VRAM footprint rather than unknown
layout. They remain in the exposure mask and retain prospective
reprojection/fences. No relaxation for unqualified modes, absent
owner, unknown extension state or PTE proof. Both board tests pass.
Native 75:00 does not identify the specific page, so the next run
must establish whether this was the actual blocker. Remaining
unproven standard register layout now shows E0..FF/page + right
SEQ/GC fields and green pipeline flags, only in traced lab.

Use the same build/pack, replace PALVDBG.386, cold boot WIN /3 /B,
report full status bar and newly generated BOOTLOG. If desktop,
exit normally, no DOS applications or screen-grab hotkey. Production
matched display/grabber, PM, guest ownership and DOS handback remain
unqualified. Resume v0290 based on actual evidence.
