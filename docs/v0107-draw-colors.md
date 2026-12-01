# v0107 — Drawing color diagnostics

Apply over v0106, including its manual Watcom `huge` -> `is_huge`
identifier correction. This release is diagnostic: no intended raster,
palette, capability, cursor or mode-switch behavior changes. It replaces
the default save trace with `DrawColorTrace=1`; `DrawColorTrace=0`
restores quiet operation. `SaveTrace=1` remains opt-in.

## Native evidence

PAL31DRV.BMP and VGADRV.BMP both 300x300, black canvas. VGA has 86311
black, 2768 red, 921 cyan pixels; Palettium has 87647 black, 1791 red,
562 white and no cyan pixels. Red fills and a red line are present;
outline-only figures are mostly invisible, polygon/freehand outlines
are white, text is black on white rather than red on black. Hand-drawn
coordinates differ, so do not compare exact geometry or counts as a
pixel-perfect oracle. PALBOOT(20261201-063442).TXT lines 161–168 shows
successful export of 300 scans; source and output index sets are
0/249/255. Prior v0106 native full 300x400 export and corrected TEST(2).BMP
confirmed red/black/white preservation. No further export change justified.

## Trace format

Each line logs 16-bit hex words, no addresses or text content. Device
code 0100=screen, 0001/0008=memory depth, 0201/0208=memory at least
128x128, FFFF=unknown/absent. Per-kind distinct record budgets of 128,
32-bit hash deduplication (possible collisions), dropped counters at
shutdown. These are task-side diagnostics, not IRQ logging.

* DRAW REALIZE: target, OBJ style, logical style, width/hatch, color low,
  color high, realized index, realized style. FFFF result fields = refused.
  Successful size queries are omitted.
* DRAW OUTPUT: target, Output style, ROP2, background mode, pen style,
  pen index, brush style, brush foreground, brush background. Values
  before mono conversion, FFFF absent. Only validated objects, pre-render.
* DRAW TEXT: target, 0 empty/1 positive count, options, ROP2, background
  mode, physical background low/high, text low/high. Extent calls omitted.
* DRAW COLOR: target, forward flag, input low/high, logical result low/high,
  physical result (FFFF for reverse). All FFFF target/result = refusal.
* DRAW BLT: target, source, ROP3, foreground, background, pattern.
  Mixed-format and source-dependent pattern transfers after operand
  validation, and source-independent draws to large memory bitmaps.
  Unused operands FFFF. Screen-to-screen fast path omitted.

The purpose is to locate where colors become black or white: the GDI
logical inputs, realization, physical drawmode, ROPs, or conversion.
No claim that all missing shapes are caused by color until tested. These
logs do not include all rejected drawing calls or every intermediate
pixel, and the hash budget may omit distinct states. Trace overhead and
native memory usage remain unmeasured.

## Validation

`make -f makefiles/Makefile.win31text test` passes with actual wrapper
host simulation (with/without BOOTTRACE). New native-shaped 300x300
fixture exercises ColorInfo and realization for red/cyan, filled rect
with cyan outline spanning a DDB selector boundary, red polyline, red
text on black, red PATCOPY, trace parsing and deduplication. Correct
explicit inputs produce expected pixels. Host simulated selectors and
screen ColorInfo delegation do not reproduce native GDI caller ABI.
Open Watcom and 86Box not available in this environment.

## Next runtime test

Enhanced mode only. Black canvas, red FG/cyan BG, outline rectangle,
filled rectangle, text, optionally outline ellipse. Save BMP and exit;
return BMP and PALBOOT.TXT. No need for another VGA image, mode switch,
full drawing test or flood fill benchmark. Keep performance backlog:
whole-image flood fill extremely slow versus VGA, cursor repeatedly
blinks, text and bulk raster paths also need profiling after correctness.
