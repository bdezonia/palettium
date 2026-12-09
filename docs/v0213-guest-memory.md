# v0213 — guest video-memory datapath foundation

## Native evidence

The v0212 IBM VGA 256KiB CROSS report passed all four direct
03/13 transitions, idle release and text recovery, exit 0.
Mode 03 SR04=03 GC05=10 GC06=0E SR01=00; mode 13 SR04=0E
GC05=40 GC06=05 SR01=21. This is an actual native text/chain4
transition result, not an inference from BIOS state.

The accompanying ET4000AX 1MiB report was v0212 CONTEXT, not
CROSS. It passed all four same-mode switches and release;
it contains no mode-03/13 verification. Preserve both submitted
reports verbatim. ET CROSS remains pending; no need to repeat
IBM or ET CONTEXT. User notified. Work below is independent.

## Host video memory, not raster operations

A captured graphics context is not just a framebuffer image:
a CPU byte read loads the four latches, and a CPU byte write can
derive its final bytes from old latches, set/reset, rotation,
logical operation, bit mask and plane enables. The latches
may originate at an entirely different address or bank. Even a
zero bit mask can copy a previous latch into the destination.

Keep the OS adapter and chipset address decoder separate from
the shared VGA datapath. vga_memory.[ch] introduces:

- PAL_VgaMemAddress: resolved canonical per-plane offset, chosen
  read plane and eligible write-plane mask. The final mask also
  applies SEQ map mask. No assumption that CPU byte offsets and
  canonical plane addresses are identical.
- Pure write modes 0/1/2/3 and read modes 0/1. Actual previous
  latch state is an explicit input; writes do not modify latches.
  Affected planes and known final bytes are returned separately.
  With unknown latches, each output bit depends only on its own
  old latch bit, so evaluating 00/FF detects latch-independent
  entire bytes without pretending partially known bytes are known.
- Observe a completed physical write into authoritative scratch
  bookkeeping. Unknown mappings invalidate all scratch evidence;
  unknown byte effects invalidate only affected scratch planes.
  Caller must guarantee actual mapping and register knowledge and
  invalidate latch knowledge after an unobserved read or reset.
  A single physical read result does not establish all four
  latch bytes; do not infer the others from it.
- Read/write a private complete PAL_VgaContextImage. All four
  plane bytes load before read-mode calculation, then latch
  state updates. Writes use the saved latches and no destination
  read. Failure of private backing I/O invalidates the image
  (may be partially written), no automatic retry or rollback.

The generic sequential decoder accepts only a known running,
extended-memory, RAM-enabled A000/64KiB sequential layout.
An explicit plane-window page is provided by the board adapter;
guard all ranges. et4k_memory.[ch] decodes read and write
selectors independently from authoritative 3CD plus segmented
extension inventory and capacity; no physical I/O. Do not map a
packed chain4 offset to a canonical plane address by guessing.
Odd/even, chain4, other apertures, unsupported mixed modes and
chip-specific aliasing remain outside this decoder; support
must be explicitly qualified. The pure logic is reusable with
future qualified decoders which provide resolved addresses.

## Ownership boundary

A VMM/OS adapter must serialize guest port and memory operations,
check rg_video_can_virtual before any private access, maintain the
authoritative register/extension and latch knowledge, and call
rg_video_set_saved(slot,0) if a backing fault invalidates its
image. The hardware-side memory functions do not grant anything
or depend on OS policy. Invalid/unsupported input is refused
before backing I/O. Physical access still requires physical
ownership and synchronized observation. No new drawing backend,
hardware acceleration, Windows driver or DOS utility changes.

The integration regression runs the real owner manager and
composite transaction: while A is physical, B reads one private
address and writes the old latches to its scratch address without
any physical access; a real grant to B restores those changed
bytes and saved latches and publishes scratch evidence. A private
backing fault then invalidates A, the simulated adapter clears
its saved flag, and a refused switch leaves B in control.

## References (behavior, not copied implementation)

- FreeVGA graphics registers:
  https://www.osdever.net/FreeVGA/vga/graphreg.htm
- FreeVGA display memory:
  https://www.osdever.net/FreeVGA/vga/vgamem.htm
- IBM VGA/XGA technical reference (May 1992 preliminary draft):
  https://www.ardent-tool.com/video/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf
- OSDev VGA hardware notes (cross-implementation differences):
  https://wiki.osdev.org/VGA_Hardware

All implementation and independent bit oracle are original C89.
Reference behavior for the documented pipeline requires physical
qualification on actual target hardware; host tests do not prove
all chips implement every mode identically.

Next: qualify the pure model against controlled real VGA physical
reads/writes and canonical address translation (odd/even and
chain4), then develop the per-VM port/access shadow and OS-level
trap/mapping adapter. Public VMM interfaces and native PALPROBE
loader remain separate milestones; S3 OEM acceleration deferred.

Host validation: full test-all exit 0, 265 PASS lines. Scalar
oracle 131072 known plus 131072 unknown-latch evaluations;
256 read-mode color compare/care combinations. Both standalone
and composite owner integration ASan/UBSan passed.
