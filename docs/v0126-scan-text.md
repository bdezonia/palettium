# v0126: ScanLR and zero-count text diagnostics

v0125 native map and diagnostic paths validated; 4090 primary bytes free.

## Shared ScanLR

Validate the start once, cache the immutable format accessor and compute
the byte row offset once. The loop bounds every x and calls the same
format accessor as rg_get_pixel. No API, layout, hardware or callback ABI
change. Byte guards and bank/selector callbacks remain. All ten formats
use this path; cursor behavior unchanged.

## Empty text

Windows 3.1 DDK ExtTextOut specifies no output for zero count without
ETO_OPAQUE and the 0x80000000 sentinel. Preserve return and validation;
do not consume the bounded error log for this normal case. No change to
actual opaque fills or glyphs. Reference:
https://dos-help.soulsphere.org/ddag31qh.hlp/ExtTextOut.html

## Validation

Makefile.gdi and Makefile.win31text targeted suites PASS, 35 messages.
46080 independent scan cases cover ten formats, both storage routes,
32 patterns, two padded rows, nine starts, four styles. Exact callback
read counts, no writes or overrides, unchanged buffers. Actual text
wrappers test options 0/4 and StrBlt for no-output sentinel and unchanged
error budget. Existing opaque-fill and spray-mask tests pass. Native
build and performance not measured; full host suite not rerun.

## Native test

Apply over v0125. Set OpTrace, PixelTrace, MaskTrace, ControlTrace,
DrawColorTrace, SaveTrace, RenderTrace and HangTrace to 0 for performance.
Keep cursor settings unchanged. Enhanced mode only: compare flood fill
on same large canvas, ordinary text, spray, normal shutdown. Save map/log.
