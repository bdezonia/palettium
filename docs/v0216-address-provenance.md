# v0216 — CPU byte location and latch provenance

## Native v0215 results

Both supplied real-DOS 86Box reports pass 68/68 writes, 260/260
reads, 2/2 mapping observations, text recovery and exit 0.
Both v0214 failures are closed on these VM configurations.
Original reports preserved under handoff/evidence.

The four adjacent markers reveal these canonical physical locations
(decimal row, bank zero):

| Organization | CPU offsets | IBM VGA | ET4000AX 1 MiB |
| --- | --- | --- | --- |
| Odd/even | 0660–0663 | 1632,1632,1634,1634 | same |
| Chain4 | 1234–1237 | 4660,4660,4660,4660 | 1165,1165,1165,1165 |

The odd/even markers occupy planes 0,1,0,1; chain4 markers occupy
planes 0,1,2,3. Final four latches are 00,00,00,00 for both
odd/even runs and IBM chain4; ET4K chain4 final latches are
91,92,93,94. The zero tuple alone cannot distinguish a retained
zero latch, an all-zero alternative row or another effect.
Do not infer latch semantics from these reports.

## Architectural boundary

Add a pure candidate *location* decoder, distinct from
PAL_VgaMemAddress (the fully resolved same-row latch datapath).
PAL_VgaMemLocation reports the proposed canonical row, read
plane and address-selected write candidates. The map mask
is NOT applied in this function. The explicit profile is
chosen by a qualified board caller, not inferred from the
CPU address or a chipset identifier in shared code.

- aligned odd/even: row = offset & ~1; parity chooses the
  pair, GC04 bit 1 selects the read plane within the pair;
- aligned chain4: row = offset & ~3; low two CPU bits select
  plane;
- packed chain4: row = offset / 4; same plane selection.

These are hypotheses generalized from the four observed
markers, not native proofs across the full windows. Limit
to compatible BIOS-like B800 32 KiB odd/even or A000 64 KiB
chain4 configurations and bank zero (caller establishes
board and authoritative bank/extension state). Reject invalid
register layouts or aperture addresses; no implicit banking.
No automatic conversion to the existing latch-aware address;
no changes to private virtual access. In particular no new
production VGA or ET4000 virtualization capability is claimed.

## ADDR diagnostic

Separate command: no repeat of MEMORY's sequential pipeline
or CROSS/CONTEXT. Only blanked mode 03h and 13h on confirmed
disposable real DOS VMs; same initial mode guard and text
recovery. No VESA, extended timing manipulation, or driver
installation.

1. Independently fill all installed canonical plane bytes
   with a unique four-byte row tag. The first three bytes are
   an invertible modulo-256 transform of low, middle and high
   address bytes; fourth is a checksum. Tags vary with
   addresses and all installed banks.
2. Two distinct prior row tags are read in sequential mapping.
   For each pertinent mode/plane-mask combination, a control
   switches to BIOS CPU layout then back without a guest
   memory read; dump physical latches through write mode 1.
   If either prior tag is lost, the transition is not a valid
   latch measurement and the mode is refused.
3. For each CPU address sample, independently reload each
   prior tag, switch into the BIOS layout, read the CPU byte,
   immediately switch back and dump the four latches before
   any oracle memory read. Compare the CPU byte against the
   predicted plane's tag. Parse the dump as a row signature:
   PRIOR (retained), SAME (predicted byte row), OTHER
   (different tagged row), UNKNOWN (not a valid tag). Two
   priors distinguish actual retention from a coincidental row.
   Latch categories are observations, not pass criteria.
4. Ordinary full-bit mode-0 CPU write with a distinct marker;
   independently inspect all four predicted row bytes for
   selected and unselected writes. Restore the row tag.
5. Scan all installed memory against the original tags,
   checking for unintended aliases/other writes after each
   touched row has been restored.

12 offsets in each layout (low addresses, v0215 sample,
top of window) plus four odd/even samples using GC04=2
and all four map enables. 28 location cases, 56 latch samples,
six no-read controls. This is bounded byte-access evidence,
not a proof of all VGA modes, read-mode 1 or masked ALU
behavior in chained layouts. Neither chain4 nonzero bank nor
other register combinations qualified. Host tests exhaustively
check the arithmetic across both apertures and separately
exercise synthetic retained, same-row and different-row
latches, plus intentionally wrong location profiles.

## Next native run

Apply v0216 atop v0215. Rebuild:

    sh dos/build-vctx.sh

Copy the fresh PALVCTX.EXE into each confirmed disposable
real-DOS VM. Run once each and save PALVCTX.TXT separately:

    PALVCTX ADDR 256
    PALVCTX ADDR ET4K 1024

First for IBM VGA, second for ET4K 1 MiB. No need to rerun
MEMORY or CROSS. May blank the display while tagging/scanning
all VRAM; destructive offscreen contents; text recovery only.
Expect location cases 16/16 and 12/12 with complete tags PASS,
2/2 suites and exit 0 IF the generalized location profiles
are correct; irrespective of result preserve the entire report.
Retained, same, other, or unknown latch samples are all useful.

Next: use measured relationship to decide whether qualified
per-VM byte routing needs independent read return and latch
loading/bypass metadata. Keep unsupported modes fail-closed.
Then per-VM register/port state and public VMM trap/mapping
adapter, before integrating a production VDD. No OEM S3
acceleration debugging. No VESA.
