# v0263 — short physical packed-bank qualification

This is a diagnostic-only release. The v0262 chipset-neutral Windows
VDD, shared VGA owner map, and production ET4000 routing are unchanged.
Do not enable nonzero packed banking on the resident reachability path
on the strength of a mocked host test.

## Why another physical measurement

The 1990 ET4000 Databook, section 3.2.3, figure 3.2.3-6 (printed p.93),
shows packed 64KiB CPU segments as 16KiB row blocks in each plane.
See the already documented source and qualification boundary in
`docs/v0261-scratch-coverage.md`. The expected physical row is
`bank*16384 + offset/4` and byte lane `offset%4`, with separate read
and write bank nibbles. That is distinct from sequential 64KiB
per-plane banking, and still not native evidence for this emulator.
The real v0207 1MiB ET4000AX mode-2E log already established BIOS
SR04=0E, GC05=40, GC06=05 and a segmented extension inventory with
independent raw-plane access. v0263 tests their relation to packed
aperture accesses, not merely packed-to-packed readback.

## Diagnostic design

1. Require explicit `PACKBANK ET4K 1024`, real DOS, initial mode 03
   page 0 80x25. Enter BIOS mode 2E, confirm packed VGA registers,
   blank and inventory the existing ET4000 extension state/KEY. No
   arbitrary clocks, extended mode programming, or VESA.
2. Through the independent existing raw sequential plane map, seed
   distinct low-seven-bit sentinel bytes in every plane of all 16
   candidate packed segments. For each 4KiB CPU block, seed the first
   and last four-byte group and the adjacent inner row guards (64
   sparse rows per bank). Independently verify all 4096 tag bytes.
3. Enter the original packed view with ordinary replace settings.
   Read all four byte lanes at both endpoints of every aperture block
   for each of the 16 banks. Select a different write bank each time
   and confirm the actual 3CD register readback. 2048 packed reads.
4. Write 1024 markers (two alternating lanes per endpoint; high bit
   set) while deliberately selecting a different read bank. Then
   return to the raw sequential plane view. All 4096 original target,
   untouched plane and adjacent guard bytes must agree with the
   independent expectation. Restore controlled register settings and
   BIOS text page/cursor, including on failure.

There are exactly 15,360 graphics aperture byte accesses on a complete
successful run: 4096 seed, 4096 reference readback, 2048 packed read,
1024 packed write, 4096 final raw readback. No full VRAM scan, no
retrace polling, no latch readback experiment, no keypress wait. This
is deliberately far shorter than LATCHREG. BIOS and text restore add
bounded overhead, so actual emulator elapsed time is not guaranteed.
The sparse checks do not prove arbitrary address alias-freedom outside
sampled rows, odd/even layouts, non-replace operations, another firmware
or board, or the packed latch address behavior; no such claim is made.

## Requested single native test

Apply v0263 over v0262 and build on the maintainer's Open Watcom host:

    sh dos/build-vctx.sh

Copy fresh `build/dos/PALVCTX.EXE` into the **disposable confirmed
86Box ET4000AX 1MiB** VM (the same setup used for LATCHREG). Boot
**real MS-DOS**, not a Windows DOS prompt. Run exactly:

    PALVCTX PACKBANK ET4K 1024

It briefly switches the display mode and exits by itself, returning
to the DOS prompt. No Windows driver replacement or SYSTEM.INI edits.
This is destructive to graphics VRAM; retain the disposable snapshot.
The tool restores ordinary text page/cursor, not the pre-test graphics
contents. Send back the new `PALVCTX.TXT` whether result PASS or FAIL.
A new report begins with `PACKBANK build v0263` after the historical
PALVCTX banner. Expected on a qualified candidate:

    PACKBANK baseline=4096/4096
    PACKBANK packed reads=2048/2048
    PACKBANK packed writes=1024/1024
    PACKBANK final target+guards=4096/4096
    PACKBANK mapping controls restored=PASS
    PACKBANK result=PASS
    Text restored=03 page 0
    Result exit code=0

Host tests model the expected packed address using a separate full
linear byte address before the divide by four. They reject swapped
read/write bank selectors, wrong scale, alias, corrupted guard row,
failed ordinary bank control, wrong layout and unsupported capacity.
The test harness bounds graphics aperture accesses to 15,360. Only
real hardware evidence will qualify the selected profile. On PASS,
add bounded packed location/coverage decoding in the ET4000 backend,
not in the Windows VDD. Then return to ordinary mode transitions and
scratch provenance when DOS has access to every row.
