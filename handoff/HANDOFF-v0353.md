# v0353 Win16 callback viewer

Apply over v0352. Keep PALRET, PALVDBG.386 and VGA.3GR unchanged.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-calls

Expect a PASS for 4/10/10. If the check fails, report the build output. On success copy tests/exes/PALGRAB.EXE to A:\PALGRAB.EXE. Run it in Windows 3.1 Enhanced mode via Program Manager File > Run. Expect a callback sample title, color bars, steady white text, blinking yellow text and blinking underline. Cover and uncover it and verify blink continues after repaint. Close normally.

The user-supplied v0352 VGA.3GR version 3.10 report matched all 24 v0351 names and ordinals. PAINTSCREEN ordinal 1 removes 4 bytes with a far load at BP+6. UPDATESCREEN ordinal 12 and GETDISPLAYUPD ordinal 18 each remove 10 with a far load at BP+12. SETPAINTFNT ordinal 11 removes 12 with far loads at BP+6, +10 and +14. Treat offsets relative to SI as untyped candidates.

The EXE exercises the three paint and polling stack shapes using its own registered context and synthetic image. It uses three opaque word slots for six unknown bytes. The boolean reply, context fields, export ordinals and parameter semantics are not a native grabber contract. The post-link check verifies RETF counts by name only. A full or partial exposure paints the committed blink phase unless a pending update can cover both blinking regions. Only successful complete submission advances the update version. Next obtain targeted evidence for HDC, origin and VM identity before bridging the Windows paint structure to the VDD. No actual DOS VM frames are consumed yet.
