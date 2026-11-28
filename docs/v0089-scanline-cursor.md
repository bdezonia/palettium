# Scanline-series cursor exclusion (v0089)

The v0088 Calculator session reported 729 scanline Output calls, 54 scanline
hints, 655 BitBlt calls, 415 text calls and 29 polyline calls, with 63 cursor
hides due to overlap and 192 shows. These are whole-session call counts,
not per-application time measurements. RenderTrace=0 remains recommended.

The Windows 3.x DDK describes Output styles 80 (OS_BEGINNSCAN) and 81
(OS_ENDNSCAN) as paired markers around a series of scanlines, useful when
GDI synthesizes filled figures. Reference: Microsoft Windows 3.0 DDK
Device Driver Adaptation Guide, Output section, available at
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/ .

For a screen series, leave the cursor visible until an actual opaque-mask
intersection requires hiding it. Subsequent draws and stationary CheckCursor
calls do not restore the cursor until the end hint. A real mouse position
change can restore it at its new position between drawing operations.
The usual draw guard is released at every DDI return. There is no additional
interrupt masking, no saved-under bypass, no change to pixel/scanline/BitBlt
algorithms, and no change to the shared hardware abstraction. Memory bitmap
hints do not open a screen series. Unrelated Output or malformed scans end a
pending series; foreground recovery and unbind discard its flags. Valid GDI
hint pairing is assumed; unexpected interleaved non-Output calls without an
end hint have not been runtime tested.

At shutdown, CURSOR SCAN BATCHES counts accepted screen begin hints and
CURSOR SCAN DEFERRALS counts end-draw checkpoints that requested deferred
redisplay, before checking for a pending move. These counts are saturating
16-bit values, shown in hexadecimal. They are not elapsed times or exact
counts of saved composition operations in all cases.

Host tests cover 32 successive overlapping draws with a stationary mouse
(one hide and one final redisplay), actual Output hint routing, failure
cleanup, mouse movement while a series is active, latest saved-under and
foreground invalidation. Native build/86Box performance remain pending.
