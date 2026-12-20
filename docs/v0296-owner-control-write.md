# v0296 — checked repeated control write

The v0295 screenshot shows D5:D5 green 34h red 82h. The first
loss is now an OUT to active 03D5h with CR34 selected. The trace
does not encode the written value, width or previous byte. The
timestamped BOOTLOG(20261220-051405).TXT matches the prior 779-byte
log through LoadSuccess = DISPLAY.drv. Red 82h still indicates a
runtime failure flag despite System_Exit returning OK under the
v0294 encoding. Normal handback remains unverified.

## Scope and hardware assumptions

[Tseng ET4000 data book, printed page 131](https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf#page=132)
documents CR34 as protected compatibility control. It affects clock
selection, output enable and translation. Treating arbitrary writes
as harmless would invalidate the assumptions behind the saved state.

The selected ET4000AX profile accepts only an exact repeat of the
seeded byte with bits 7, 5, 4 and 2 clear (no 6845 compatibility,
translation ROM or tri-state). Both byte and indexed word forecasts
use the effective selector. Non-bank row projection still forces
closure of existing mappings before the physical OUT. The original
write is issued once. Afterward require exact Misc, active selector,
CR34 data and bank readback. No shadow rewrite, synthesized write,
replay or recovery of a blocked configuration. Ordinary demand
admission is still required. Other extension writes remain unchanged.

## Diagnostics

A refused indexed OUT can now carry a prior byte supplied by the
board. On a later page refusal the generic trace encodes 80h OR
the six-bit index, requested byte on the right and saved byte in
green. For this backend B4:xx green yy means CR34 requested xx
with saved yy. This is the original request, not proof that the
hardware latched it. Equal bytes can still be outside the supported
profile. D6:D5 green 34 indicates failed verification of a candidate
repeat. The red exit encoding is unchanged. A changed value requires
further review before qualifying a transition.

Host fixtures use synthetic register values. They cover mono and
color ports, KEY with Misc IN, CR34 read, byte and word OUT,
pre-write page closure, fresh demand admission, unchanged backing
coverage, changed control bits, excluded modes, failed fence, bad
Misc, bank and data readback, and a previously blocked state.
Native write value, desktop and DOS return remain open.
