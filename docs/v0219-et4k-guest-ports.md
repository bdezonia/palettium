# v0219 — ET4000AX private bank-port boundary

## Architecture

The shared VGA port and memory service remains chipset-neutral.
The ET4000AX adapter, et4k_guest_ports.[ch], adds byte IN/OUT
of port 3CD on the existing ET4K_ExtRegisters bank byte, not a
parallel guest bank shadow. All other supported byte and indexed
word transactions delegate to the unchanged baseline VGA model.

The adapter checks the same background ownership grant as VGA
and requires the actual ET4K_ContextIo binding of the saved
image. A wrong adapter refuses without interpreting opaque
extra storage. Missing or invalid extension inventory or an
incompatible CR36 aperture mapping revokes that saved image;
the physical owner is unaffected. No real I/O or bank cache
access occurs during private transactions.

The allowed new bank selections use the SAME validation helper
as the sequential memory decoder. In its established segmented
plane layout, 256/512/1024 KiB have 1/2/4 plane pages respectively.
3CD high nibble selects the read page and low nibble the write
page. A byte outside these qualified bounds is refused without
modification. No wrapping, aliasing or clamping guessed. Raw
captured 3CD readback is retained even if it falls outside this
narrow sequential subset; this does not establish a valid memory
mapping. Packed linear rendering banks are a different address
interpretation and have not been changed.

Writes to the bank byte do not change VGA address-mode registers.
Nonzero bank chained/odd-even access still refuses in the memory
decoder (v0216/v0217 only qualify bank-zero routed mappings).
A successful bank write does not imply subsequent memory I/O
is supported. The VMM must handle refused events explicitly;
it must not silently drop them or forward them to another VM's
physical device.

## KEY lifecycle: explicit boundary, not emulated yet

Existing context capture/restore intentionally establishes KEY
access using the caller's ensure_key callback. Native PALVCTX
uses the 3BF=03, active 3B8/3D8=A0 sequence, including after
reset. The ext inventory does not record the guest's incoming
KEY latch state, and the current successful restore ends with
KEY enabled. Thus treating guest KEY writes as successful no-ops,
or storing a software boolean without physical replay, would
misrepresent what a guest can observe after a switch.

At this milestone all KEY/mode-control reads and writes and
arbitrary extension selectors/data remain UNCONSUMED. Word OUT
to bank/KEY or unsupported indexed extensions also refuses
without changing the saved selector. No new extension register
replay or native KEY path has been added.

Before allowing guest KEY transitions, qualify this lifecycle:

- Starting from both enabled and disabled states, observe the
  effect of each byte and interrupted/unrelated accesses in
  the enable and disable sequences.
- Measure active/passive color/mono mode-control behavior and
  access to 3CD under each KEY state; distinguish KEY operations
  from unrelated mode-control effects.
- Establish what state can be tracked from observed guest I/O
  and reset notifications, and what requires an explicit
  qualified initial state. Never infer lock state from plausible
  extension-register readback alone.
- Determine a safe replay order, including whether restoring
  lock or a partially completed KEY sequence affects latches,
  AC/DAC phases, or final sequencer clock. Do not add a final
  callback that violates the existing no-status/no-aperture
  rule after hidden-phase replay.

Keep these measurements in the planned consolidated native
qualification utility rather than introducing another standalone
user test. Until then, the bank model is usable within the
existing known-enabled boundary, not a complete ET4000AX BIOS
or DOS port emulator.

## Host evidence

Tests exercise all 256 bank-byte values at each of the three
capacities, checking both nibbles and unchanged rejected reads.
The actual owner manager + register + VRAM + latch integration
uses guest ports to select bank zero before chained accesses.
A separate round trip uses unequal read/write pages at larger
capacities, reads a private byte from the last read page, writes
the first write page, grants the VM, and verifies all planes,
bank readback, latch state and AC/DAC state. Checks include
zero physical operations while background, wrong adapter and
physical-owner refusal, unsupported KEY/extension and word OUT,
and revocation on damaged extension inventory.

No production driver, installation, DOS utility or native
qualification change. Next: OS-neutral virtual status timing
provider and a consolidated port/latch/KEY qualification pass,
then public Windows VMM trap/mapping integration. No VESA or
OEM S3 workaround.
