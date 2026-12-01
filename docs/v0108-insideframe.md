# v0108 — Nominal inside-frame pens

Incremental over v0107. Native Enhanced-mode PALBOOT(20261201-065316).TXT
lines 220–222 records two rejected OBJ_PEN requests: style 6, width 2,
RGB 000000FF (red) and 00FFFF00 (cyan). BARRY.BMP contains black 87525,
red 1885, white 590 and zero cyan pixels (300x300). v0107's trace records
no dropped states, subject to deduplication and its existing scope.

Windows PS_INSIDEFRAME is valid. The DDK RealizeObject documentation
requires nominal solid one-pixel pens when GDI must simulate unsupported
wide/styled lines (https://dos-help.soulsphere.org/ddag31qh.hlp/RealizeObject.html).
The shared realization helper already does this for styles 0–5 but
incorrectly rejected 6. Expand the valid logical-style range to 6; the
physical object layout, null-pen handling, color mapping and native
capability flags are unchanged. Unknown styles >=7 still fail.

The actual Win16 wrapper regression with style 6 and width 2 failed on
v0107 at the initial size query (exit 134), then passed on v0108. Test
both screen and huge DDB realization and red/cyan drawing; verify solid
width-one physical objects, rejection of style 7 and previous color,
mask, DIB, clipping and ROP regressions. `make -f makefiles/Makefile.win31text test`
and `make -f makefiles/Makefile.win31link test` passed. Full project-wide
suite not rerun; native Watcom compiler and 86Box unavailable here.

This fix is not proof that all missing geometry or text defects are
resolved. Incoming text draw modes in the native trace already contain
black/white colors; the trace does not establish why. No text renderer
change yet. Unsupported patterned brushes are also observed and remain
outside this patch. Keep DrawColorTrace=1, SaveTrace=0 defaults.

Next: Enhanced only. Black canvas, red FG/cyan BG, outline and filled
rectangle, outline ellipse, text; save BMP and exit, send log and BMP.
No repeated VGA or Standard-mode test. Flood-fill speed/cursor blinking
and other performance work remain deferred until rendering correctness.
