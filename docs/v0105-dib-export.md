# v0105 — Trace bitmap export

## Native evidence through v0104

Radio/check glyphs work in Enhanced mode (user). Paint 300x400 color
canvas appeared mostly red and black before save, but some tools/shapes
were absent and text colors appeared incorrect. Separate rendering
issues remain; do not infer them from the exported BMP alone.

User PALPNT.bmp: 300x400, 8bpp BI_RGB, 256 palette entries, 120000
pixel bytes, only indices 0 (93882 pixels) and 1 (26118 pixels).
Palette entry 1 is white; all other entries black. VGAPNT.bmp: same
size, 4bpp, 16 palette entries, pixel indices 0, 8, 9, 15.
PALBOOT(20261130-061320).TXT lines 238–251 show 300x400 8bpp huge DDB,
selector increment 8, 218 scanlines/segment, 136 padding bytes.
The original DDB and exported BMP may have different color content.

Win3.1 DDK `dispdibspalette.html` explicitly documents identity
translation for 8bpp GetDIBits on an 8bpp palette device, so do not
change the 8-to-8 mapping without evidence. `DeviceBitmapBits` supports
huge DDBs, but raw DIB buffers must still fit a single segment; the
120000-byte full export could return FFFF (GDI simulation). Actual
native transfer band size and direction were not logged by v0104.

References: https://dos-help.soulsphere.org/ddag31qh.hlp/dispdibspalette.html
and https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/ section 3.4.1.

## Diagnostic implementation

No changes to rendering, palette mapping, supported formats, DIB conversion,
return values, cursor, hardware or mode-specific code. `SaveTrace=1` default
in unified driver, `ControlTrace=0` default; MaskTrace and RenderTrace remain
off. Optional INI switches still work. Bounded 64 nonzero get requests;
48 successful GetPalette calls and 32 reverse ColorInfo calls after first
get. No extra reads from GDI buffers and no mouse interrupt file I/O.
Source/output index sets are collected during successful transfer, not by
an extra scan. This adds temporary per-pixel diagnostic overhead during get.
All numeric fields in logs are hex words.

- SAVE GET: op, get flag, start scan, scans, data present, translate present,
  DIB bpp, low compression word, low colors-used word.
- SAVE SOURCE: op, DDB bpp, width, height, DIB stride (low word), selector
  increment, segment bytes low/high (zero for single segment).
- SAVE BUFFER: op, requested bytes low/high, far offset, fits single segment.
- SAVE SRC LO/HI and SAVE OUT LO/HI: op, eight 16-bit masks for indices
  0–127 or 128–255. Bit 0 of the first word is the first index; bit 15
  is index 15 or 143 respectively. Source and output sets distinguish
  missing source colors from conversion collapse. Only emitted on success.
- SAVE RESULT: op, returned scan count or status (FFFF unsupported, 0 error).
- SAVE PALETTE: most recent get op (0 before first), start, count, nonblack.
- SAVE COLOR: most recent op, input low/high, returned low/high, device present.
- Shutdown: SAVE TRACE EVENTS/DROPPED.

Palette logging cannot prove what GDI writes to disk; reverse ColorInfo
trace is sampled after a get and may not capture pre-get palette construction.
If no get call occurs, GDI may use a different export path. Do not read
invalid selectors or bypass the existing raw DIB buffer guard.

## Verification and next test

Clean complete C89 host test-all PASS. Actual exported wrapper tests check
color-index sets, palette entries, huge DDB band crossing, rejection of
full 76800-byte raw transfer without accessing tiny buffer, size query,
trace budget and off switch. Unified profile tests verify both modes'
settings and activation isolation. Native Watcom compiler and 86Box not
available here; link/resident audits and actual save remain unvalidated.

Enhanced only: create a 300x400 color image with easily visible solid red
and black/white areas, save BMP, capture PALBOOT.TXT and BMP. If convenient,
a small 128x128 save in the same session isolates buffer-size effects, but
not required. No donor VGA retest or Standard retest needed. Use existing
build/resource workflow and unchanged SYSTEM.INI. Keep performance work
on roadmap after correctness.
