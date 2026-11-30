# v0104 — Solid-pattern ternary raster operations

## Native evidence

v0102 Paint drawing cursors confirmed in both Standard and Enhanced by
user. Calculator and Clock passed Standard. Enhanced Paint circle and
filled-circle invisible against black image with red/gray fore/back;
other tools may lose background color. Not yet compared with donor VGA.
Do not assume these are fixed by this patch. Large DDBs validated v0099.
Filled rectangle hang no longer reproduced in Standard; outline uncertain.

v0103 Enhanced log PALBOOT(20261130-052137).TXT: startup and shutdown
successful; native repaint permissions 93/93; control trace 196 events,
0 dropped. All 27 B8 operations fail, all 169 others succeed (F0 149,
CC 8, 88 6, 66 6). Startup copies the 56x39 mono resource into a 240x15
mono atlas. Calls 0042/0044/0046/0048/004A are 14x13 from atlas to screen,
background FF, foreground 00, nonempty source, brush supplied, return 0.
Each follows a successful F0 background fill at the same destination.
Thus the observed glyph draw is refused, not missing a bitmap resource.

## Implementation

ROP3 B8 = ((D XOR P) AND S) XOR P = (D AND S) OR (P AND NOT S).
Previously pal_win16_bitblt_impl delegated source-dependent transfers to
pattern-independent rg_gdi_blit_color, which rejects B8. Same-screen
fast path likewise could not accept ternary operations.

Add rg_gdi_blit_pattern in shared common/rg_gdi_blit.c: supports all
256 truth tables with a solid destination-format pattern for INDEX1 and
INDEX8. Source-independent operations ignore source and use existing
solid fill path. Pattern-independent operations use existing binary
path. Uniform all-zero/all-one patterns reduce to a binary truth table;
all monochrome destinations fall into this case. Other patterns use
joint clipping, existing mono/color translation, per-pixel truth table
and overlap-safe traversal. Identity of aliased surfaces is supplied by
adapter, as in existing binary blit. No patterned/hatch brush support
for BitBlt, no new depth support, no new hardware acceleration interface.

Win16 adapter factors out validated solid-brush decoding, including the
v0102 object mono conversion. True ternary screen-screen and memory
transfers now route to new helper. Existing binary same-screen and
source-independent paths remain. Null/invalid/non-solid required brush
fails before writes. ControlTrace remains on by default for validation;
no changes to mode gating, cursor, huge addressing, resource binding,
capability flags, or chipset code. New fallback per-pixel path is not
performance optimized. Native brush style/physical color not captured by
v0103, so actual glyph correctness remains to be tested.

## Tests

Clean complete C89 host test-all PASS. Independent oracle compares all
256 ROP3 codes for all four 1/8bpp pairs and four pattern selections with
joint clipping, plus 1024 same-surface overlap cases. Native-wrapper
host simulation covers 14x13 non-byte-aligned monochrome atlas B8 with
bg FF/fg 00, mixed-bit solid brush, exact changed/preserved pixels,
invalid/null brush refusal, and screen-to-screen ternary path. Existing
cursor synthesis and huge DDB tests pass. Host simulation is not a native
ABI test. Watcom/86Box not available; native link, timing and visual
validation pending.

## Runtime

Overlay v0103. Build and bind resources per v0097 baseline; retain all
INI settings. Enhanced: open Paint Image Attributes and verify radio
and check glyph outlines, selected state and changes upon label click,
close/reopen. Capture PALBOOT (B8 should return 1). Standard: repeat
briefly and check Paint cursor and Calculator/Clock. Keep v0103 binary
for rollback. Defer circle/filled circle and color investigation until
control fix validated. Retain text failure 0004, memory Pixel/ScanLR,
shared text/bitmap/fill performance, additional OS targets and hardware
on roadmap.
