# v0302 — corrected ET4000AX reset measurement

The [v0301 DOS report](../handoff/evidence/v0301-RESET-native.TXT)
identifies the expected build and 1 MiB adapter. Both BIOS modes reached
the entry latch check, returned FAIL, and exited through a verified
mode 03 page 0 text restore. Both failures preceded the tested SR00=01
write. No reset, CR3F or post-reset retention result can be inferred
from this run. PALVCTX writes PALVCTX.TXT in the DOS working directory.
The host COM2 file belongs to the Windows VDD trace.

The old error combined two checks, restoring the temporary reference
mapping and reading the latches through CR22. It did not record which
check failed. Using CR22 was a probe defect. The [v0260 native
results](../handoff/evidence/v0260-ET4K-LATCHREG.TXT) already showed
00,00,00,00 at CR22 across all 16 cases while the independent mode-1
latch transfer and VRAM check passed in every case.

## Measurements

One command runs four passes on fresh, BIOS-initialized layouts. First
come the two memory passes, then the two latch passes. Each pair uses
mode 03 with bank 00h and mode 12h with bank 11h. Each pass seeds and
checks the 1 MiB pattern before the tested sequence.

* The memory passes take the pre-rekey A000 samples and compare every
  byte of VRAM after reset. There is no latch dump into a scratch row
  during those measurements. They can finish even when establishing an
  entry latch witness would fail.
* The latch passes load a known row and use the existing ET4000AX
  banked VGA write-mode-1 snapshot routine. The first aperture transfer
  of a snapshot deposits the current four latch bytes into a separate
  seeded scratch row. The routine reads those bytes and restores the
  scratch contents, latches, mappings and selectors. It checks the
  expected bank. Each report distinguishes a map restoration failure,
  a failed transfer, and a mismatch in the returned plane bytes.
* After release, the latch pass skips the A000 reads that would load
  other latch bytes. It takes its sample after the extension KEY and
  inventory checks, before any intervening aperture read. This measures
  the whole release/rekey sequence. The latch pass can overwrite the
  seeded scratch row during observation, so the independent memory
  pass establishes the full-VRAM result.

The C89 host regression rejects a CR22 selection by the RESET probe.
It checks that failed entry and post-release latch witnesses leave both
memory results available. A separate injected corruption of the scratch
row must be detected by the full memory passes even when latch checks
pass. The recorded successful [host-model output](../handoff/evidence/v0302-RESET-host-model.txt)
is an example for reading the report. Native v0302 results are pending.

The system-only VDD still awaits evidence to qualify the sequencer
reset and CR3F access. The v0301 DOS text restore is a result for
PALVCTX's BIOS recovery only. Windows desktop startup and normal
Windows-to-DOS return remain open.
