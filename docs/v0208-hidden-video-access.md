# v0208 — hidden VGA access phases and ET4000AX restore boundary

## Native qualification received

All twelve v0207 ET4000AX cases passed in 86Box on the user's configured
cards. Exact reports are retained in handoff/evidence/v0207-ET4-{256,512,1024}.TXT.

| Configured KiB | Bytes captured in each case | Modes | Result |
| ---: | ---: | --- | --- |
| 256 | 262144 | 03, 12, 13, 2F | 4/4 PASS |
| 512 | 524288 | 03, 12, 13, 2E | 4/4 PASS |
| 1024 | 1048576 | 03, 12, 13, 2E | 4/4 PASS |

Every capture/restore returned identical expected and actual latch
bytes (1F,46,AD,14), all original mapping checks and active text/cursor
recoveries passed, every log ended with exit 0. This qualifies the
v0207 physical-plane path, including bank boundaries and the nonzero
scratch addresses, in the tested emulator. The extension-register
replay was intentionally not attempted (register replay=0). Combined
with v0206 IBM VGA, this gives a native-qualified common plane engine
for the tested boards, not a full VM context or bare-metal guarantee.

Observed CR32..37 = 28,00,08,00,43,0E for 256/512 KiB and the last
byte 0F for 1024 KiB; SR6/7=00,FC, AC16=00, 3CD=00 in all cases.
The inventoried extension configuration was identical across the
selected modes at each capacity. CR37 is NOT a valid capacity oracle:
the two smaller configurations report the same value. These observations
do not prove other BIOS revisions, clocks, modes or DOS clients will
share that configuration.

## Access phase model

IBM VGA's attribute address/data flip-flop cannot be read directly.
Its address can be read at 3C0, and reads from the currently decoded
Input Status 1 reset the flip-flop. Writes to 3C0 alternate between
selector and data; reads from 3C0/3C1 do not advance the phase.
The VGA DAC has direction, address and RGB component cursor; an
address write starts a new cycle, and a complete RGB triplet advances
the address (wraps at 255). Direction can be checked via the DAC state
register; the in-progress RGB component is hidden. Reading data in a
write cycle or writing data in a read cycle has undefined effects.

Reference: IBM VGA/XGA Technical Reference, May 1992, pp. 2-89/90
(AC), 2-104/106 (DAC); https://bitsavers.trailing-edge.com/pdf/ibm/pc/cards/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf
Only interface facts were used, not code or assets.

New hardware/vga_planar/vga_access.[ch] is a small, C89 per-client
access shadow, independent of OS and rendering. Tracks:
- Misc bit 0 for color/mono Status 1 decoding.
- Attribute index/PAS and address/data phase.
- Normal 6-bit DAC read/write direction, next entry, component 0..2.
- Incomplete write's red/green prefix, even if the DAC delays committing
  an entire palette entry until blue arrives.

Independently known fields have validity bits. After invalidation a
known port operation may reestablish its specific field (e.g. correct
status read establishes AC address phase, explicit DAC address write
establishes DAC direction and entry). Unknown state is never silently
declared known by guessing a hidden phase. Read-mode 3C8 is not used
to infer a DAC read cursor. Opposite-direction DAC data access or
contradictory visible readback invalidates the DAC shadow. Pending
component values are taken from actual completed guest writes,
not ordinary palette readback.

The adapter must observe **all** completed guest byte transactions in
order, including BIOS, asynchronous and interrupt-originated access;
internal save/restore I/O is NOT guest I/O. Seed only at an actually
established normalized boundary (AC address phase, DAC write address
0). Invalidate on missing/ambiguous transactions, resets or unsupported
I/O widths; the model does not decide whether word I/O can be split.
No direct access to an untracked hardware port by a guest, no
hidden-DAC command sequence, no arbitrary HiColor DAC support.
This is not full device emulation (ordinary attribute/palette contents
and physical aperture traffic remain separate concerns).

## Experimental capture/replay

pal_vga_access_capture validates the per-client shadow and checks
visible color/mono, AC selector and DAC direction (plus write address
at complete RGB boundary). It then invokes the existing normalized
VGA snapshot, intentionally allowing normalization to discard hardware
partial phase while keeping the authoritative guest shadow immutable.
The caller must already own and quiet the board. This is a native
qualification target: actual partial-write termination behavior and
DAC cursor semantics vary by implementation; we model both immediate
and RGB-buffered commit and do not claim native evidence for them yet.

pal_vga_access_replay requires an already verified same-board target
register/palette image, actual screen blank and running sequencer,
compatible saved index and misc. Replays the DAC address, consumes
read components and compares to saved palette or writes the tracked
pending prefix, verifies visible direction/address where defined;
then reconstructs the AC selector and next-write phase. The final
hidden state cannot be read destructively for verification: test by
continuing the original guest transaction. No further AC/DAC/status
polling is permitted between this final replay and the resumed client.

## ET4000AX extension restore boundary

The native logs support proceeding within the observed compatible
configuration, not bulk replay of the vendor's memory/clock/timing
registers. et4k_capture_extensions now checks actual index selection
and restoration for every inventoried field, including AC selector,
before declaring the inventory valid. et4k_restore_extension_bank
captures current inventory under the explicit KEY/blank/normalized
AC preconditions; requires identical CR32-37, SR6/7, AC16 and
segmented IBM-compatible CR36[5:4]=00. Only then writes/verifies the
target 3CD selector. On failure tries to return to entry selector
and reports failure. No configuration-field writes; caller must
invalidate renderer cache. No claim of KEY state restoration; the
adapter must reestablish known extension access after synchronous
reset. Guard applies before final AC phase replay.

## Where the pieces fit

A future owner switch must have this ordering (not a live VDD yet):
1. Revoke outgoing physical access and drain all work; capture the
   outgoing per-client access shadow without further guest events.
2. Obtain authoritative original scratch bytes BEFORE aperture reads;
   capture registers, extension inventory, raw planes and latches
   under verified blank/ownership. Internal I/O must not mutate the
   retained guest shadow.
3. Validate incoming board configuration. Establish the qualified
   baseline, coordinate KEY/reset ordering, restore and verify base
   registers with blank held. For incompatible extensions fail closed.
4. Restore full physical planes and latches, restore the saved 3CD
   (when applicable), verify extension/readback and mapping.
5. Restore hidden AC/DAC phase LAST. Unblank without AC/DAC/retrace
   accesses, and only then publish grant. Any failure faults ownership.

Remaining hard problems: exact authoritative scratch bytes for
arbitrary guest aperture writes (not simply an offscreen guess),
full trap coverage, IRQ/BIOS and OS virtualization, real VMM entry
and .3GR protocol. A reserved address is only safe when enforced for
all guest and display operations; a shadow must model the actual VGA
pipeline and mode-dependent bank addressing. The existing native
qualifier generates known data, not arbitrary DOS clients. Do not
claim VDD independence until native transitions actually pass.

No native Windows driver or S3 changes. Keep S3Accel=0 and defer OEM
S3 debugging. No VESA. Next: native partial-transaction continuation
qualifier plus composite ownership and scratch tracking, before
connecting these components to live VMM services. PALPROBE native
link/Enhanced loader check still outstanding.
