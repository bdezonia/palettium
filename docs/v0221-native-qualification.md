# v0221 — consolidated PALVCTX QUAL experiment

This is measurement, not a new VDD or a new hardware policy. It
builds on the accepted v0216 native address evidence and shared
v0217–v0220 private memory/port/timing code. No Windows driver
or production hardware adapter changes.

## Run once per known board

Build in the repository root with Open Watcom:

    sh dos/build-vctx.sh

Copy build/dos/PALVCTX.EXE to a disposable DOS VM snapshot.
Run from real DOS (not a Windows DOS box), BIOS mode 03,
80x25, page zero. Explicit board selection is mandatory:

    PALVCTX QUAL 256
    PALVCTX QUAL ET4K 1024

The first is IBM VGA 256 KiB; the second is ET4000AX 1 MiB.
For a confirmed 256/512 KiB ET4000AX use its actual capacity
instead. Do not run on S3, an unspecified adapter, physical
production hardware or a VM containing unsaved work. Test
intentionally changes registers, palette and VRAM. It resets
to BIOS mode 03 and verifies the saved text page and cursor.
A disposable VM snapshot remains the recovery boundary.
Return each separate PALVCTX.TXT (overwritten on each run).
This is one execution per board; no Windows Standard or
Enhanced mode tests, no screenshots or MAP files needed.
Report header must be v0221.

## Measurements

Every section restarts from a checked BIOS mode; setup checks
RAM enable, running sequencer, expected mode/layout, screen
blanking and, for ET4K, segmented extension inventory. Failed
initial setup refuses all work; independent section failures
do not suppress following observations after a fresh mode set.

* DAC: set known entries 255/0, write 1, 2 or 3 components,
  readdress to read and observe actual RGB plus neighbor.
  Repeat partial prefixes with a write readdress. Distinguish
  COMPONENT, TRIPLET, UNKNOWN. Full triplet and neighbor
  are controls, not assumptions about partial behavior.
* MASK: toggle one implemented bit per selected register
  (19 cases in GC0–8, SR2/3/4, cursor CR0A/0B, palette AC02,
  AC11–14) preserving captured other bits. Report raw new
  and restored readbacks. Deliberately do NOT write arbitrary
  reserved bits or change timing. This is a sampled
  preservation check, not exhaustive qualification of each
  mask or every possible VGA mode. No aperture access while
  mapping bits are changed. Failure to restore is a control
  failure, a new-value mismatch is an observation.
* STATUS: 200,000 bounded reads each with SR1 screen-off
  clear and set; counts 00/01/08/09, bit0 and bit3 transitions,
  samples with bit7 inverse to bit3, and VR-without-DE.
  No real-time frequency inferred from CPU-dependent sample
  count and no unbounded retrace wait. Independent active
  status read tests AC data-to-address reset. No IRQ writes.
* WRITE-LATCH: in BIOS mode 03 and 13, 2 CPU offsets times
  2 independent prior latch rows per mode. Pre-seed known
  four-plane row tags, verify control mapping transitions
  without a guest CPU write preserve latches, then perform
  one mode-0 ordinary replace CPU write and mode-1 raw dump
  BEFORE any aperture read. Report actual post-write latch
  bytes and provenance where recognizable; distinguish
  retained vs changed. Independently check selected/unselected
  destination planes. This qualifies only sampled bank-zero
  routed replace-write cases, not all chained write modes.
* KEY (ET4K only): compare enabled, 29h mode-control only,
  complete candidate disable (29h then 3BF=01), first enable
  byte only, second byte only, enable interrupted by a Misc
  read, passive mode-control port and reenabled. Observe
  status0, active mode-control, AC16 before/after and after
  reenable, and 3CD trial selection readback. Use only
  AC16 bit7 palette-bypass (screen blank, no aperture access)
  as a reversible protected-bit write oracle; restore known
  AC16 and bank after reenable and verify. No CRTC memory
  timing, mapping, bus, ROM, clock or other extension writes.
  The AX databook describes enable and protected AC16;
  disable sequence is documented in the later W32 manual
  and is a *candidate* on AX, not a known AX guarantee.
  At 256 KiB only bank zero can be selected so bank
  protection cannot be inferred from a successful write of 0.
  No claim of exact KEY phase replay, mono mode or reset
  persistence; new policy will depend on actual reports.

A successful return means all measurement sections completed
and controls passed (5/5 IBM, 6/6 ET4K). It does NOT mean
every measurement agrees with the current software model.
Unknown DAC policy, a stalled observed status bit or changed
post-write latches remain evidence to interpret. Nonzero
exit means setup, control, I/O or recovery failure; send the
report even if it failed. Host mock tests deliberately cover
different DAC policies and latch/KEY observations; they are
not hardware evidence.

## References (original code)

Tseng Labs ET4000 Graphics Controller Data Book (1990),
pp. 102–103, Input Status 0/1 (KEY enable and bit7 inverse VR),
p. 158 AC16 (palette bypass and KEY protection).
https://www.bitsavers.org/components/tsengLabs/Tseng_Labs_ET4000_Graphics_Controller_1990.pdf

Tseng Labs ET4000/W32i data book, 5.1.2 Input Status 0,
p. 80 (candidate disable sequence).
https://www.dosdays.co.uk/media/tsenglabs/tseng-labs-et4000-w32i_586d04176c.pdf

Next: evaluate actual v0221 reports, record explicitly
qualified capability profiles and refine shared model only
where evidence supports it. Then public VMM trap/clock/
mapping integration, retaining C89 and no VESA or OEM S3
acceleration workaround.
