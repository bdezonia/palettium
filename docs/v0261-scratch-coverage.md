# v0261 — scratch row provenance from actual page exposure

## Native v0260 result (86Box ET4000AX, 1MiB)

See the exact user log `handoff/evidence/v0260-ET4K-LATCHREG.TXT`.
All 16 CR22 comparisons failed: the selected register returned 00 00
00 00, even as all transport checks AND independent latch/VRAM checks
passed. BIOS modes 03,12,13,2E, both KEY candidates. Text restore PASS.
This is negative evidence for that tested ET4000 implementation, not
proof about all VGA-compatible chips. Do not try more CR22 probes on
this board. The unqualified resident CR22 branch was removed; retain
the small isolated shared routine and qualification test only for a
future documented/qualified board, not an active hardware route.

## Simple reservation by provenance, not a guessed offscreen address

After a verified restore the private image describes every physical
plane byte. While that image is the physical owner, its backing is
immutable (existing owner/registry virtual-access gate). Keep a
monotone bitmap of 4KiB canonical row groups that could have been
written, regardless of map mask and write data. 32 bytes cover even
the existing 4MiB total context bound. Treat every directly mapped page
as potentially written, even for a CPU read. Track the union across
bank changes, NOT merely the mapping in effect at capture. At the
fenced switch, the scratch row can be chosen from any untouched group.
Obtain four original bytes from the old private backing before starting
VRAM capture; no aperture read or guessed bytes. The established
write-mode-1 latch save and repair path is unchanged.

This is dynamic reservation by proven reachability, independent of
screen geometry, and does not reserve a particular address from every
program. It can be used for either system or DOS owners. It cannot
guarantee a row when an owner can write every row or changes to an
unqualified layout. Then continue to refuse capture without writing
VRAM. This is preferable to corrupting even an offscreen guest byte.
The full reachability policy must eventually address unrestricted
full-capacity foreground DOS (selectively withheld pages or another
qualified ownership policy).

## Connected implementation

- The common `PAL_VgaScratchCoverage` begins only with the exact
  immutable saved backing after verified physical restore. Mark
  inclusive canonical row ranges; lose all provenance on invalid
  input; choose a row from a clean group and read its four original
  bytes before any capture writes can modify backing. No allocator.
- After successful resident context restore with explicitly selected
  existing qualified board profile (IBM 256KiB or ET4000AX 1MiB),
  seed observed CPU map from the restored register image and bank
  from the same validated actual ET4000 binding. NONE preserves the
  v0259 conservative path. No automatic qualification.
- The actual native page dispatcher records each possible writable
  A0..BF page before attempting mapping. Use the existing canonical
  sequential decoder and qualified bank-zero routed replace profile
  at both page endpoints (monotone on a decoded page). Never infer
  packed nonzero bank scale. Unsupported pages/mappings poison
  the ledger for this owner interval.
- Forward each owner byte or atomic indexed word OUT unchanged.
  Observe actual ordinary SEQ/GC mapping selection and data
  readback, Misc Output, write-bank selector, active CRTC selector.
  This uses ordinary index/data reads, not AC/DAC/status or VRAM.
  Every applicable change marks ALL previously exposed pages in the
  new layout. A synchronous reset, ambiguous selector, unknown
  extension write, contradictory observed mapping read, or unknown
  route forfeits evidence; no reconstruction from an unqualified
  register state. If no pages were exposed, old row bytes remain
  known. Other standard palette data writes do not change mapping.
- Native switch capture can recover known scratch bytes from a
  clean group even if the original row is exposed and modified.
  Same backing identity must match. After capture/fault no ledger
  persists; restore seeds a new immutable baseline.

This follows the conventional page/trap ownership path. No private PM
selector, permanently writable mapping or new driver render protocol.
The 3D4/3B4 timing registers and standard AC/DAC access are not by
themselves CPU address decoding. The policy is bounded by the
existing board/mode qualification and assumes all physical owner
ports/mappings and any BIOS traffic are routed through these hooks.
Actual Win386 serialization, page aliases, I/O readback and selected
DDB identity still need native validation. No installable VDD yet.

## Necessary next milestones

The system driver's typical ET4000 packed INDEX8 mode uses **nonzero
banks**; the existing v0216 qualification only establishes physical
plane-row provenance in bank zero. Tseng's *ET4000 Databook* (1990), section 3.2, fig. 3.2.3-6
(print p.93, PDF p.94), explicitly diagrams each 64KiB packed
segment as four 16KiB physical plane blocks. This supports the
candidate canonical row equation `bank*16384 + offset/4` for
mode 2E, unlike a sequential bank's `bank*65536 + offset`.
See https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf#page=94
and SR04 description p.141. The already qualified bank-zero
result is consistent; do not infer the 86Box nonzero bank scale
solely from successful packed-to-packed transfers. Next conduct a
small, bounded physical row/alias test of packed-bank endpoints and
independent read/write bank selection, with sparse sentinel rows
rather than repeating the slow complete VRAM LATCHREG suite. Add
only verified mapping equations. Then apply the coverage invariant to
the system driver's real modes and decide how to protect a row for DOS
clients that expose all of VRAM. Also address extension/BIOS mode
transitions: the current cautious epoch terminates on unsupported
state; no claim of general BIOS mode-change coverage.

Validation includes actual-shaped host native page dispatch and bank
writes, old scratch mutation, switch/capture/replay, bank-union and
full exhaustion, unsupported layouts and contradictory read, plus
bank-zero aligned/packed/odd-even profile boundaries.
