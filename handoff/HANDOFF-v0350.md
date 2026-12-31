# v0350 Win16 viewer and grabber inventory

Apply over v0349. Keep PALRET and PALVDBG.386 unchanged.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-view

Copy tests/exes/PALGRAB.EXE to a writable A: floppy. Start Windows 3.1 Enhanced mode. In Program Manager choose File > Run and enter A:\PALGRAB.EXE. The first paint replaces A:\PALDISP.TXT. Look for color bars, steady white PALETTIUM on blue, a blinking underline cursor and a blinking yellow PALETTIUM. Cover and uncover the window, close it and return the report and any visual issues. Do not install a driver.

The viewer supplies synthetic glyphs, palette and cells. pal_grab_paint emits bottom-up 4bpp DIBs one text row at a time. GDI clips the centered sample. The report counts fully accepted bands on first paint, so clipping can affect it. The executable reads [boot] 386grabber and inspects the configured NE file in the system directory or at the specified path, without loading it. The report is metadata only. A configured file is not proof of the currently loaded module.

Inspect names and exported ordinals before defining the loader interface. Metadata alone does not establish parameter layouts, calling conventions or VM identity. The viewer does not transfer a live frame or register as a grabber. Next verify the paint context and design the matched PM transfer. Keep the renderer outside the VDD.
