# v0141 — reconcile native VGA reference and fixed16 PCOLOR

## Native evidence

Unmodified user report: handoff/evidence/v0140-PALVGA.TXT.
Build v0140, display.drv=VGA.DRV, winflags=00000C29 (Enhanced).
640x480, four planes, one bit per plane, 16 colors, raster 46D9.
Public BITMAP size 14 bytes; small 19x3 pitch 4 and large
640x480 pitch 80. All sixteen GetNearestColor calls return exact
requested RGB; SMALL PASS, HUGE PASS, RESULT PASS. Five 48-byte
GetBitmapBits dumps and 27 lines of 19 RGB samples, including
large bitmap rows 203..205 and 407..409 crossing our predicted
huge layout boundaries. No private header or selector read.

## Corrected layout candidate

Decode all 285 pixels in the five public byte dumps using

    offset = (4*y+p)*pitch + floor(x/8)
    bit = 7 - (x mod 8)

and logical index = sum of bit p * 2^p. Each of the 16 requested
colors maps consistently to exactly one index. Using the former
plane-sequential candidate with this same mapping gives 274/285
mismatches; even allowing a different color permutation does not
resolve its inconsistent per-color indices. Padding is unspecified
and contains nonzero values in the native dumps, so do not compare
unused bytes as colors.

The Windows 3.0 DDK pre-release April 1 1990 diagrams (pp. 12-24
through 12-26) describe interleaved RAM scanlines and an EGA-facing
plane-sequential layout. The final DDK adaptation guide section
12.3.1 likewise illustrates four interleaved planes in huge RAM;
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/
The v0139 interpretation of the small bitmap layout was overly strong.
v0141 changes the staged small DDB provider to the observed
row-interleaved pattern, using the same per-raster-row organization
as the huge candidate. Retain all selector bounds, word alignment,
padding preservation and 64 KiB size checks. The actual PRIVATE
Win3.1 DDI small and huge layouts remain candidates rather than
proven: GetBitmapBits is a public API, GDI may transform bytes.
Confirm on first live activation with controlled instrumentation.

## Reference fixed color table

Public plane 0 red, plane 1 green, plane 2 blue; plane 3 intensity
with gray indices 7 and 8 as follows:

| Index | RGB (red-green-blue) |
| --- | --- |
| 0 | 000000 |
| 1 | 800000 |
| 2 | 008000 |
| 3 | 808000 |
| 4 | 000080 |
| 5 | 800080 |
| 6 | 008080 |
| 7 | 808080 |
| 8 | C0C0C0 |
| 9 | FF0000 |
| 10 | 00FF00 |
| 11 | FFFF00 |
| 12 | 0000FF |
| 13 | FF00FF |
| 14 | 00FFFF |
| 15 | FFFFFF |

This is the public data's **raw plane index order**, not the order of
the probe's BGR COLORREF inputs, and not a BIOS DAC order. Expose as
an immutable RG_ColorTable for a candidate fixed color model;
shared RGB match/lookup unchanged. The hardware palette/attribute
map must be explicitly set so a screen nibble and a memory nibble
with the same index have the same color. Do not use BIOS defaults
for this profile. DAC rounding affects displayed RGB intensity
but canonical logical colors are the Windows table above.

## PCOLOR contract

DDK 12.3.3 and ColorInfo (DDK link above) leave physical color
representation to the driver; GDI passes the driver-defined long
integer to drawing operations. Therefore Palettium proposes its own
zero-extended nibble PCOLOR for PLANAR16, consistent with its
raw INDEX4 renderer and candidate storage plane significance.
This does not infer the internal Microsoft VGA.DRV PCOLOR format.
Forward ColorInfo maps literal RGB through the reference model
and returns canonical RGB and PCOLOR; reverse decodes the nibble.
Planar DRAWMODE physical background and text DWORDs must both be
valid nibbles; return separate renderer values. Refuse palette tags,
invalid indices, missing pointers and output aliasing atomically.
Far access/range checks remain the native adapter's responsibility.
No live ColorInfo, DRAWMODE, brush, or pen changes yet; this is a
host-only boundary contract. Mono targets remain separate.

## Next testable step

Native DOS candidate for explicit fixed16 palette/attribute mapping
on BIOS mode 12h, using the v0137 plane provider and a compact chart.
Read back programmed mapping and representative colors; preserve
text-mode restore and Q-only report/screenshot workflow. Then wire
Palettium fixed color/objects and native DDB dispatch while staging
screen lifecycle, split Win16 local cold code as needed and audit
native map. Do not advertise 16-color until the required paths and
lifecycle are in place. Preserve v0136 reference and S3 milestone,
software fallback and emulator measurement caveats.
