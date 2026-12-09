# v0205 — complete base-VGA plane memory and explicit latch experiment

## Scope

The independent v0203 ownership policy and v0204 register/packed
memory components remain unchanged. This is a separate C89 hardware-side
module, not a native DRV, VDD, grabber or VM snapshot implementation.
A complete VGA card has four physical 64KiB planes (256KiB total).
Text, character-generator/font, planar and chain-4 display organization
are ways of accessing that memory; they are not separate storage formats
requiring separate save algorithms. Copy raw physical bytes, not decoded
characters, pixels or visible rectangles.

`hardware/vga_planar/vga_planes.[ch]` stores the complete physical
image in the existing RG_VideoStore interface:

```
plane 0  00000h..0FFFFh
plane 1  10000h..1FFFFh
plane 2  20000h..2FFFFh
plane 3  30000h..3FFFFh
```

This canonical plane-major format is an internal memory backing, not
a DOS aperture address space or on-disk file format. It includes every
physical byte, including plane 2 fonts, unused text pages, plane 3 and
offscreen memory. Neither guest text mode nor bitmap geometry limits
its size. All offsets/counts remain C89/Win16-safe; 64KiB arithmetic
uses unsigned long, and transfer counts are capped at 65535 bytes.
Caller supplies scratch (restore splits it in halves for verification),
storage and synchronous status-returning aperture callbacks. Backing
must not alias video hardware or workspace.

For this iteration the physical card/mapping must be independently
confirmed as base VGA with 256KiB accessible through four sequential
planes. The existing ET4000AX packed-memory transfer (v0204) is
unchanged. Do not assume 512KiB/1MiB Tseng or another SVGA can be
completely addressed through these four 64KiB subranges; verified
hardware-specific extended mapping is a prerequisite. The common
algorithm is independent of initial text/graphics mode, not a generic
SVGA capacity detector.

## Temporary CPU mapping

Preconditions: exclusive physical ownership by the OS adapter (ordinary
clients revoked), verified A000 aperture, memory enabled (Misc bit 1),
sequencer running, display already blanked. No mode-setting, timing,
clock, CRTC, DAC, feature, font selector, bank or extension register
changes. No sequencer reset: this only changes CPU memory addressing
and the graphics memory pipeline, not clocks. No assumption that no
guest is executing; the adapter is responsible for actual serialization.

The code reads and retains the original sequencer/GC index selectors
and all modified registers before making any data writes. It verifies
the selected index before each write and checks readback. On initial
setup it masks all plane writes, turns off chain-4 and odd/even addressing
and selects extended memory, A000 64KiB aperture, and sequential
organization. Read mode 0 selects each read plane (GC4), while direct
write mode 0 selects each plane through SR2. Set/reset is disabled,
rotation and logical operation are normalized, mask is FFh so all CPU
bits are written. Reserved bits and display shift mode bits are retained.

| Register | Temporary CPU transfer fields |
| --- | --- |
| SR02 | Write mask zero except selected plane(s) |
| SR04 | Bits 1..3 = 06h (extended, sequential, not chain-4) |
| GC01 | Set/reset enable low nibble zero |
| GC03 | Rotate/logical operation bits 0..4 zero |
| GC04 | Read map bits 0..1 select plane |
| GC05 | Read mode 0, write mode 0, no odd/even; mode 1 only for latch dump |
| GC06 | Low nibble = 05h; graphics, no chain odd/even, A000 64KiB |
| GC08 | FFh full bit mask |

All four planes are captured/written, not just the visible bytes.
Restore subsequently rereads ALL planes after all writes and compares
to the original backing (detects corruption or aliases when expected
planes differ). Active mapping is restored on both success and failure,
including best-effort restoring every register after partial setup and
restoring the original write mask last. This returns the mapping at
entry, not a different client's saved register image; higher-level
register restore is a distinct operation. Failure to restore mapping
is itself a failure, not an indication that physical access is safe.

## Graphics latches — why there are explicit contracts

Reading even one VGA aperture byte loads four graphics-controller
latches from the corresponding plane address. A normal memory copy
therefore gives a correct memory image but destroys the prior latch
state. Ordinary port reads cannot discover the four original latch
bytes. IBM's VGA programming considerations document using write
mode 1 to record the latches in VRAM, following reconfiguration to
sequential maps if necessary. The original contents of the chosen
location cannot be found by reading it immediately before the dump:
that read has already replaced the latches.

We provide a memory-only operation (pass both latch arguments NULL;
explicitly not a complete saved context), OR an experimental latch
preserving operation. There is no hidden fallback.

For capture, the adapter supplies a PAL_VgaLatchScratch containing a
physical plane address (0..65535, same offset in all four planes) and
the authoritative original four bytes at that address. The caller
must genuinely know these bytes BEFORE any hardware read (e.g. an
explicit reserved scratch policy with known contents or exact trapped
memory tracking). Never assume that the last byte or an offscreen
area is unused, nor read it first to guess. We do not yet have such a
policy in a native DOS VM. Buffer ownership and lifetime are explicit.

Sequence:
1. Establish the temporary mapping through port I/O only, no CPU
   aperture reads. Set SR2 to all planes, GC5 write mode 1. Write a
   dummy CPU byte at the scratch address; each selected plane receives
   its existing latch value.
2. Read all four scratch planes in read mode 0 into PAL_VgaLatchImage.
   Return to direct write mode 0 and repair the scratch with the known
   original bytes. Verify this early repair before bulk capture;
   if mismatched attempt repair again but fail the snapshot.
3. Capture all 256KiB, including the repaired scratch bytes.
4. Reconstruct the original latch state: stage the saved latch bytes
   into the scratch using full-mask mode 0 writes, then read them
   back (each read loads all four latches) and compare. Repair scratch
   again using only mode 0 writes. Perform no further aperture reads.
   Restore original mapping through ports; only then set latches.valid.

For restore, the target original scratch bytes are read from the
incoming backing before hardware is touched. Do the full memory
write and verify passes before reloading latches as step 4. The
incoming latch image and backing are not modified. A final readback
of the repaired scratch would itself replace the latches, so write
callback success is required but not physical proof of the last
repair. In particular, all writes must avoid implicit aperture
reads; memory-move implementations that read destination first
are unsuitable. Port operations must not unexpectedly change latches.
This is an explicit experimental hardware assumption to qualify
natively, not a statement that every clone behaves like the mock.

On errors no snapshot may be treated as complete. If an error occurs
after recording original latches, the capture attempts best-effort
rebuild even after backing failure. Cleanup attempts mapping repair
as well. A failed write might be partial, and a failed save can alter
scratch, mapping or latches. It is the v0203 ownership manager's job
to latch fault and deny grants; never proceed as if rollback were
guaranteed. Correct caller-supplied scratch bytes cannot be proven by
this algorithm; lying about them can lose data. No native use yet.

## Testing

New standalone Makefile.vgaplanes participates in the complete host
suite. Mock independently models the four latches (every read loads
all four, mode 1 copies selected latches, mode 0 direct write does not
reload), plus memory/pipeline checks. Test full 256KiB across simulated
text, chain-4 and non-default planar organization, 257/65535-byte
workspace lengths, full plane and scratch byte comparison, latch restore
at address 0, 65535 and 32769, no final latch-changing read, mapping
and original index restore even when incoming layout differs.
Also test invalid size/arguments/blank/running/RAM, rejected mapping,
cleanup write failure, partial store or aperture failure, bad early
scratch repair, corrupted physical writes, plane aliasing, invalid
latch image and failed final latch repair. No assumptions based solely
on visible image match.

This establishes portable memory and latch sequencing in simulation,
not physical VGA or clone correctness. No new native driver rebuild.

## Next steps

- Build a separate DOS diagnostic with verified card/mapping setup
  and independently known scratch pattern on a disposable VM, to
  qualify actual plane transfer and latch semantics before wiring
  these functions into a native ownership callback. Preserve original
  mode/text state and avoid tests against live Windows.
- Establish real ET4000AX extended register inventory/replay policy
  across text/planar/packed modes; do not write board timing/ROM
  registers blindly or guess extended planar capacity.
- Track virtual register selectors, AC address/data flip-flop, DAC
  transfer state and BIOS/IRQ state explicitly. A complete physical
  VM snapshot still needs these, full extended memory coverage,
  VMM lifecycle and public VDD/grabber interfaces.
- v0202 PALPROBE Watcom link and Enhanced boot validation remains
  pending; no claim of VMM entry or native independence yet.
  Continue to defer OEM S3 acceleration and VESA.

## References (interface facts, not copied implementations)

- IBM VGA/XGA Technical Reference May 1992, VGA Function,
  sequencer/memory modes, graphics controller 2-85/86 and
  latch save considerations 2-97/98:
  https://www.ardent-tool.com/video/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf
- FreeVGA memory and graphics register reference:
  https://web.eecs.umich.edu/~ryanph/jhu/cs318/fall18/project/specs/freevga/vga/vgamem.htm
  https://courses.cs.vt.edu/~cs3204/fall2007/pintos-stanford-anon/specs/freevga/vga/graphreg.htm
- v0204 register image and ET4000AX packed transfer:
  v0204-video-registers.md.
