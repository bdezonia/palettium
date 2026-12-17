# v0264 — qualified packed owner reachability

## Native evidence (not a model)

`handoff/evidence/v0263-ET4K-PACKBANK.TXT` preserves the submitted
86Box ET4000AX 1MiB DOS result verbatim. PACKBANK build v0263, mode 2E,
SR04=0E GC05=40 GC06=05, CR36=43 CR37=0F SR06=00 SR07=FC AC16=00.
Baseline 4096/4096, read 2048/2048 over every bank and all 4KiB-page
endpoints, 1024 marker writes with independent read bank, final targets
and untouched guards 4096/4096. Register controls and text recovered;
exit 0. This supports the documented 64KiB packed segment mapping
against the independent sequential plane view:

    row = selector * 16384 + floor(aperture_offset / 4)
    lane = aperture_offset % 4

The high 3CD nibble selects the read segment and the low nibble selects
the write segment. The earlier sequential mapping uses 65536-byte rows
per selected plane page, not this packed formula. Native testing was
sparse and did not prove arbitrary out-of-sample aliases, packed latch
loading/retention, other capacities, alternate extension settings, or
non-replace pipelines. The implementation is restricted accordingly.

## Backend implementation and limits

`hardware/tseng/et4000ax/et4k_memory` now exposes a byte-location-only
helper. Caller must select the existing qualified 86Box ET4000AX 1MiB
profile and supply trusted observed registers. The helper uses the
shared bank-zero packed byte-location calculation and adds the selected
segment's 16KiB row displacement. It checks 1MiB, the sampled CR36,
CR37, SR06/07 and AC16 values, running chain4 A000 64KiB organization,
all-plane mask, ordinary mode-0/read-mode-0 replace, full bit mask,
no enabled set/reset or rotate/ALU. It does not manufacture a latch
address or a complete routed I/O transaction. The conservative
extension signature is deliberately the measured one, not a claim
that each bit independently controls the memory map. A different
signature can be added later if independently qualified; the existing
bank-zero/ordinary sequential scope is not narrowed.

`hardware/tseng/et4000ax/et4k_owner_map` selects the new mapping when
chain4 and either selector is nonzero. Marks the inclusive range of
only the WRITE segment for each exposed 4KiB CPU aperture block.
Coverage remains a monotone union of all possible writes across port
changes, over all planes and conservative 4KiB canonical row groups.
A read-bank-only change does not consume additional write-reachable
rows. The existing common seed/capture/restore and coverage selection
code stays unchanged, as does the Windows resident VDD port/page
adapter. The independent base-only compile/link guard still runs.

No change to the private guest packed nonzero routing: those reads
would have to reconstruct latch contents, which v0263 did not test.
`et4k_memory_route` and private guest bank writes retain the earlier
restriction. Native physical ownership still needs system/VMM/DDB
integration. This is not an installable independent VDD; the current
Windows display driver is unchanged. No further native test requested
for this source-only integration.

## Host checks

- Exhaustive byte-location oracle across 1MiB in both directions
  (2,097,152 byte locations), all 256 read/write selector combinations
  at boundaries, and refusal for unsupported register/pipeline/board
  signature, wrong capacity or out-of-aperture address; output remains
  untouched on refusal. The older nonzero-bank latch route still refuses.
- Actual-shaped native owner port/page dispatch in the host model:
  separate read and write bank, accumulated old write reachability,
  first/last aperture pages, writes in banks zero, five and fifteen,
  scratch relocation away from the old and highest rows, full VRAM and
  independent latch capture/replay, restored raw 3CD and new epoch.
- Full 16-bank exposure consumes all 64 canonical 4KiB row groups. No
  arbitrary scratch address is guessed; capture refuses before any
  aperture write. Unsupported pipeline change or contradictory physical
  bank read loses provenance permanently until the next verified restore.

## Next architecture priority

Return to a **shared** ownership policy, independent of the tested
chipset: handle ordinary legitimate BIOS/extension mode transitions
without falsely treating a changed configuration as a writable-row
proof. Design a bounded scratch-protection/mediation mechanism for
clients that reach all VRAM; unlike the current dynamic untouched-row
ledger, the protection must explicitly prevent or account for writes
before granting physical access. Preserve actual latch behavior and
private backing invariants. Do not solve these problems by reserving a
Tseng-specific fixed address, adding a permanent framebuffer alias, or
silently reducing available guest memory. Revisit private packed
latch qualification only when needed for an actual shared routing
milestone. Maintain chipset-independent Win386 code and no VESA.
