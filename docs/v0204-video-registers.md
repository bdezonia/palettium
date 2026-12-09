# v0204 — VGA register and ET4000AX packed-memory foundations

## Scope and ownership

Builds on v0203's independent ownership state machine. This batch adds
hardware-side components, not a complete capture/restore callback for
RG_VideoOwner. None is called by the currently working DRVs or v0202 VxD.
No hardware I/O is attempted in the development shell; all validation is
through a mock. Native PALPROBE build/boot is still pending. No changes
to OEM VDD interfaces, S3, mode initialization or rendering.

The existing RG_Hardware/RG_Device contracts continue serving display
rendering. New VGA register handling shares the existing serialized
port interface type (PAL_VgaPaletteIo); this is independent of planar
drawing. ET4000AX shares that base through documented common registers
and supplies its own extension inventory and packed aperture transfer.
The new RG_VideoStore is a caller-owned backing interface with 32-bit
or larger offsets, exact capacity, and status-returning chunk transfers.
It does not allocate memory or assume a contiguous near pointer.

## Inventory and coverage

An exact hardware-state claim must include state that is not directly
readable as a normal register. We do not silently ignore these fields.

| Layer | Contract implemented now | Still needed for full virtualization |
| --- | --- | --- |
| Base VGA | Misc Output, Feature Control; indexed SEQ 00-04, CRTC 00-18, GC 00-08, AC 00-14; index selectors, AC PAS, PEL mask, all 256 DAC RGB entries | Board-validated replay, AC hidden phase, DAC read/write subindex and component phase, retrace/IRQ policy |
| VGA memory | No direct memory access by register module | Four physical planes, font/text/offscreen memory, latches and safe staging workspace |
| ET4000AX extensions | Read-only CRTC 32-37, SEQ 06/07, AC 16, bank 3CD | KEY lifecycle, board-dependent clock/mode and mapping replay, extra registers on specific revisions, DAC variants |
| ET4000AX memory | Full installed bytes in explicitly validated packed 64KiB A000 mapping; original bank selector restored | Planar/text context preservation and correct mode-dependent mapping during handoff |
| OS/VM | None in this batch | VMM/BIOS state, traps, VM lifecycle, DOS graphics/text and matched grabber |

The original VGA documents state that graphics latches and the AC
address/data flip-flop are not available through ordinary register
reads. The documented latch technique uses a VRAM scratch location:
writing latch contents and then reading them back. That can destroy the
old scratch data or perturb latches if done in the wrong order. Future
code must explicitly establish safe scratch/virtual tracking and save
all memory, rather than assume a free offscreen byte. DAC access has
a separate read/write/index/component state machine. IRQ pending and
scanout counters cannot be treated as static register image fields.
For arbitrary DOS/VM switching, trap/track access phases in software
or establish another verified hardware-specific save mechanism.

## VGA implementation

`hardware/vga_planar/vga_state.[ch]` supports trusted, same-board
register images at a quiescent normalized access boundary. Require a
running sequencer and ordinary 6-bit DAC. An adapter has to confirm
the board/mode and exclude half-completed guest register accesses.
Read/write port callbacks intentionally match the existing platform
abstraction; reads cannot distinguish bus errors returning plausible
values. No arbitrary untrusted image replay or probe.

Capture retains original selectors (including the AC address/PAS), all
captured register values and the original screen-off bit. It temporarily
blanks the display for AC/DAC access, reads all 768 DAC components in a
defined read cycle, normalizes DAC write address 0, resets the AC to
address phase, and returns the original clocking value. It never accesses
aperture memory. Unsupported DAC data or stopped sequencer invalidates
the output. Normalization is a real state change, not an invisible
read-only operation; caller must accept the stated boundary.

Restore takes a distinct scratch register image, supplied by caller
rather than consuming a large ring-0 stack buffer. It holds synchronous
reset for the Misc Output/clocking transition, verifies the new port
selection before accessing its CRTC, keeps screen-off set, unlocks
CRTC 00-07, writes target 11 last (restoring protection), restores
graphics/attribute/DAC/feature state, restores selectors and checks
readback before optionally releasing blanking. A hold_blank option is
for future multi-stage restore. It does not imply memory or extension
state has been restored. Readback mismatch is a failure; best effort
blanking is not a substitute for the ownership fault latch. Do not
grant clients on failure. Do not replay timings from one board onto
another, or generalize this sequence to an extended mode without
coordinating all applicable extended clock/configuration bits.

## ET4000AX implementation

`hardware/tseng/et4000ax/et4k_state.[ch]` has two independent jobs:

- Inventory the documented extension register groups, using correct
  current mono/color CRTC selection and the shared index-preserving
  readers. The caller must attest KEY is already enabled and the
  sequencer running/blanked; no automatic writes to 3BF/3D8/3B8.
  The inventory is not a detector, not all board-specific state, and
  not a verified complete image. It writes no configuration registers.
  This is intentionally not a generic replay of CR32/36/37 or SR7:
  they describe memory timing, address mapping, data-path/bus and BIOS
  ROM configuration. Restore only validated changeable fields after
  board-specific invariants and clock transitions are established.
- Transfer all 256, 512 or 1024 KiB physically installed memory when a
  known, exclusively accessible packed INDEX8 A000 64KiB banked mode
  has already been established and scanout blanked. Conservative SR/GC
  checks reject odd/even, planar, set/reset, masked or unsupported
  transfer pipelines. They do not prove physical layout. The adapter
  must confirm mapping/size independently; never use this as a VRAM
  alias probe or general VGA/ET4000 plane saver.

RG_VideoStore read/write operations are synchronous and can fail.
Scratch is caller-owned (1..65535 bytes); transfers split at 64KiB
boundaries, use former block callbacks if available or scalar aperture
access, and verify the actual 3CD bank selection. A full verify pass
after ALL restore writes catches aliasing that immediate bank readback
could miss (if expected banks differ). Capturing an incorrectly
configured/aliased board can still return plausible data; capacity and
mapping confirmation are preconditions. Exact aperture reads/writes
must be supported by platform callbacks. They affect graphics latches.

Both bank nibbles are read from actual 3CD (not from stale cached values),
the transfer selects each full bank with both read/write nibbles, and
restores original 3CD on success or attempts it after failure. Reconcile
both cached nibbles on successful final register restore, with cache
validity cleared, so future use forces explicit bank selection. Never
trust a failed bank restore. The original value is the value at transfer
entry; saving/restoring the client's final bank along with other
register state is a separate future composite operation. No video mode,
clock, KEY or extended-configuration writes during packed memory copy.

## Validation

New standalone `make -f makefiles/Makefile.videoregisters test`
automatically participates in test-all.

Mock exercises:
- full 256-entry DAC image, alternate color/mono port selection, AC
  phase normalization, exact register/index replay, synchronous reset
  and protected CRTC access, hold-blank and final restore;
- stopped sequencer, bad DAC read, dropped Misc Output/CRTC unlock/GC
  writes, invalid input and scratch alias rejection;
- untouched extension registers and VRAM during baseline replay;
  read-only extension inventory with explicit KEY/blank precondition;
- full packed backing transfers for all three installed capacities,
  scalar/block paths, 257/65535-byte chunks, bank boundaries, unequal
  original read/write selectors and intentionally stale renderer cache;
- invalid backing/scratch/layout, ignored bank select/final restore,
  backing I/O failure, corrupted physical writes and bank aliasing.

The mock models protocol constraints (reset, blank, protection and
address/data phases), not analog clocking or physical chip behavior.
Do not deploy snapshot/replay as a native VDD yet.

## Reference material (interface facts only)

- IBM VGA/XGA Technical Reference, May 1992 draft, VGA Function pp.
  2-41 onward, 2-97/98 programming considerations and 2-104/106 DAC:
  https://bitsavers.trailing-edge.com/pdf/ibm/pc/cards/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf
- Tseng Labs ET4000 Graphics Controller Data Book 1990, register
  descriptions pp. 100-111, 115 onward, 138-142, 158, Rev E addendum:
  https://www.dosdays.co.uk/media/tsenglabs/Tseng_Labs_ET4000_Graphics_Controller_1990.pdf
- FreeVGA register access notes:
  https://www.scs.stanford.edu/20wi-cs140/pintos/specs/freevga/vga/vgareg.htm
- Existing Palettium ET4000AX bank/capacity and standard VGA mode
  implementation; `dos/et4k_demo.c` packed-layout check.

## Next

Develop a four-plane memory transfer under explicitly controlled
VGA memory organization, with text/font/offscreen preservation,
bounded storage and tests for mapping/plane side effects. Track
unreadable state and safe latch preservation before claiming an
arbitrary VM image. Establish ET4000AX extension replay boundaries
(immutable board data vs per-mode/per-VM state) via native read-only
DOS inventory and documented ordering, before writing extension
registers. Complete the v0202 independent VxD smoke test; do not
infer successful VMM entry from host fixtures. Later connect verified
components to RG_VideoOwner only after all required context components
are captured and restored. Preserve the known-good software DRV.
