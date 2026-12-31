# v0351 Viewer margin correction

Apply over v0350. No driver or configuration changes.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-view

Replace A:\PALGRAB.EXE with tests/exes/PALGRAB.EXE. Run from Program Manager in Enhanced mode. Cover and uncover the lower edge. The black area should extend to the border and both blinking elements should still work. The viewer reuses A:\PALDISP.TXT.

The v0350 native report showed all 16 GDI bands accepted. The screenshot showed uncovered client space below the 256-pixel sample. The viewer now registers a black class brush and limits timer invalidation to the two blinking areas. The renderer still receives full rows and GDI clips to the update region.

See docs/v0351-vga-grabber-exports.txt for all 24 named exports of the configured VGA.3GR. Next establish the actual paint context and calling conventions for PAINTSCREEN and UPDATESCREEN. Export flags alone cannot establish these. No live guest transfer yet. Keep PALRET and PALVDBG.386 unchanged.
