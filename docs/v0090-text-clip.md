# Win16 empty text clipping (v0090)

Runtime report: v0089 Calculator initial button rendering is now acceptable.
The successful quiet trace records 27 scanline batches and 50 deferrals,
no cursor mask mismatches, successful hook removal and BIOS restoration.
A second Enhanced-mode session hung after the upper-right Calculator window
control was clicked. Its quiet log stops with two TEXT FAIL REASON=000C
entries and no shutdown. This is not a complete call-by-call trace, so the
last logged failures do not establish the hang location. Reason 000C also
occurred in earlier sessions that exited normally.

In pal_win16_text, intersection of the individually validated lpClipRect
and ETO_CLIPPED rectangle could produce reversed horizontal or vertical
bounds. rg_gdi_text_glyph rejects such bounds; the fill path can reject them
too. A regression added to the actual Win16 wrapper failed against v0089.
Normalize the internal intersection to zero area on disjoint axes, keeping
validation of caller-provided rectangles intact. The shared renderer already
supports zero-area clips. Preserve text extents, background semantics and
cursor exclusion. Do not change the scanline batching or raster algorithms.
If reason 000C recurs, report bounded glyph/target/clip context even in quiet
mode. Coordinates in the trace are hexadecimal signed 16-bit words.

Tests: disjoint horizontal, vertical and both-axis intersections with
ETO_CLIPPED and ETO_OPAQUE|ETO_CLIPPED; transparent and opaque backgrounds;
positive drawing and negative extent calls; zero-count opaque draw;
touching edges; rejection of genuinely malformed input. Assert untouched
pixels and normal return extents. Both traced and untraced host wrappers
pass; full clean host regression suite passes. Native Watcom compilation
and whether the window-control hang is fixed remain unverified.

Runtime: keep RenderTrace=0, rebuild/bind/audit PALWIN31.DRV as usual.
In a disposable VM, launch Calculator, click the same control, then if
responsive restore the window and exit Calculator and Windows. Preserve
PALBOOT.TXT before restarting after a hang. If the hang persists without
000C, use targeted call tracing in a separate experiment rather than assume
that the last prior failure caused it. Defer Paint changes.
