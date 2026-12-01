# v0109 — Monochrome text physical colors

Incremental over v0108. Native Enhanced test BARRY2.BMP has 86374 black,
2369 red, 965 cyan and 292 white pixels (300x300). User reports shapes
look much better and possibly only text remains wrong. Native
PALBOOT(20261201-071137).TXT lines 220–223 confirms both style-6 pens now
realize correctly (F9 red, FE cyan). The v0108 change is general: styles
0–6 are accepted, non-null pens become solid one-pixel nominal pens for
GDI simulation; unknown styles are rejected. Width and color are not
special-cased. This does not imply every downstream ROP, brush or clipping
combination is implemented or native-tested.

Line 211 records DRAW TEXT 0001 0001 0000 000D 0002 0000 0000 0001 0000:
opaque text to a monochrome DDB, physical background 0, foreground 1.
Previously the text path incorrectly applied a color-to-mono BitBlt
background-match rule and forced background bit 1. For physical mono
colors 0, 1 and FF, honor each independently. Retain old fallback for
other indices pending evidence. No screen/8bpp text, BitBlt, palette or
geometry algorithm changes. This fixes a definite inversion, but may
not suffice for Paintbrush's final red text: GDI's mask transfer and
logical colors still need investigation.

Add DRAW LOGICAL trace (kind 5, existing per-kind deduplication and
budget). Fields: device, count class (0/1), options, physical background
low/high, physical text low/high, logical background low/high, logical
text low/high. DRAWMODE logical colors at byte offsets 24/28 after
justification fields; read only for nonnegative text calls with a
32-byte range fitting the selector. See Windows 3.x DDK DRAWMODE and
ExtTextOut contracts (https://dos-help.soulsphere.org/ddag31qh.hlp/ExtTextOut.html).
Trace assumes a complete DDK DRAWMODE as provided by GDI; no new API
imports. Diagnostic hash storage grows by 512 bytes plus counters.

Validation: make -f makefiles/Makefile.win31text test passed, including
normal and traced C89 actual-wrapper tests for all four mono bit pairs
in transparent/opaque modes and FF white, logical color trace, and
prior huge DIB, cursor-mask and geometry regressions. Host simulation
only; full project-wide suite and native Watcom/86Box not run.

Next: Enhanced only, black canvas, red foreground/cyan background,
text only. Save BMP, exit, return BMP and PALBOOT. Do not retest all
shapes or VGA. Performance (flood fill, cursor churn, text, blits)
remains deferred until correctness. Pattern brushes and other DDI
coverage gaps remain open.
