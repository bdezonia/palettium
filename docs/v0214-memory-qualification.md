# v0214 — physical VGA guest-memory qualification

## Accepted prior evidence

The supplied v0212 ET4000AX 1024 KiB CROSS report (preserved verbatim
in handoff/evidence/v0212-ET4K-CROSS.TXT) joins the IBM VGA report.
Both completed four direct 03h/13h ownership switches, memory and
register replay, release, text recovery, and exit 0. ET4K has equal
non-bank extension inventories (CR32–37 28,00,08,00,43,0F; SR06–07
00,FC; AC16 00), distinct bank selectors 32/23 and 10 key calls.
No claim for other mode pairs or actual Windows VDD integration.

## MEMORY suite

A separate destructive PALVCTX MEMORY command exercises the v0213
resolved byte pipeline against actual CPU A000 writes and reads in
BIOS mode 12h, under verified blanked planar mapping. An independent
raw-plane diagnostic seeds and reads canonical memory. No production
driver changes or chipset-specific alternate write pipeline.

* 64 write cases: four hardware write modes, four logical operations,
  four combinations of host data, rotate, set/reset, bit mask and
  plane mask (including zero mask). Load all four physical latches
  from a known source row, write a distinct destination row; use
  write mode 1 to dump the post-write latches before any oracle read.
  Compare all four destination bytes against the shared pipeline/
  scratch observer and check the source row was preserved.
* 260 read cases: four selected plane reads and every one of 256
  color-compare/color-care combinations. Check final read-mode-1
  latches with an independent write-mode-1 dump.
* ET4K uses unequal read/write bank selectors (source last page,
  destination page zero) when capacity permits.
* Empirical address organization: in BIOS mode 03h and 13h, clear
  installed plane memory through independent sequential mapping,
  return to BIOS CPU addressing, write four distinct markers at
  B800:0660–0663 and A000:1234–1237 respectively and read them
  back. Independently dump the last read's four latches, then scan
  every installed plane byte for the four unique markers. Report
  actual plane and canonical decimal address (bank*65536 + offset).
  The same-row comparison is an observation, not an assertion
  of a particular address formula. No formula is added to the
  production decoder in this revision.

The two host address models (compressed and aligned) intentionally
produce different canonical addresses. Their results do not establish
hardware behavior. Fault injections verify error reporting for read,
write, latch, layout and ET linear-mode mismatches.

## Native run (disposable confirmed VGA/ET4000AX DOS VM only)

From the patched repo (on top of v0213):

    sh dos/build-vctx.sh

Copy fresh build/dos/PALVCTX.EXE to the VM; boot directly into DOS
(not a Windows DOS box), standard 80x25 mode 03h, page zero.
Run exactly once on each confirmed board/capacity:

    PALVCTX MEMORY 256
    PALVCTX MEMORY ET4K 1024

First command is for IBM VGA, second for the confirmed 1 MiB ET4K.
The screen may go dark while testing and scanning installed VRAM.
Do not interrupt; use disposable snapshots. The test clears all VRAM
and restores the initial visible text page and cursor, not arbitrary
previous offscreen contents. Save PALVCTX.TXT separately after each
run. No prior CROSS rerun required.

Look for 64/64 write, 260/260 read, 2/2 address observations, text
restored and exit 0. Keep the entire report even on failure or
same-row DIFFERENT. Mapping samples do not qualify all offsets,
bank boundaries, map selects or odd/even/chain4 latch semantics.
The next step is evidence-based shared address decoding, then
per-VM port state and public VMM access trapping/mapping.
