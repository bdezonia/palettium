# v0206 — standalone physical VGA context qualification

This milestone adds PALVCTX.EXE, a small 16-bit real-DOS diagnostic
using the existing C89 v0204 register and v0205 plane primitives.
It is a controlled experiment, not a VDD, grabber, display driver,
general VGA detector or full system snapshot. No Windows build/runtime
path is changed. S3 OEM acceleration remains deferred.

## Native test prerequisites

**Use only a disposable 86Box VM snapshot with a base IBM-compatible
VGA card configured for exactly 256KiB (four 64KiB planes).**
Do not use S3 Trio64, ET4000AX, other SVGA, Windows DOS boxes, DOS
extenders or a production DOS system. The command-line capacity is an
operator assertion, not autodetection. Exit Windows entirely first;
the program checks the Windows multiplex interfaces (INT 2Fh,
AX=160Ah/1600h) as a guard, not a conclusive proof of standalone DOS.
Boot clean DOS without resident display/mouse software or background
video access. Start in normal BIOS color mode 03h, active page 0,
80x25. The diagnostic is destructive to video memory including
offscreen pixels, other text pages and fonts. It attempts to restore
only the active text page, its cursor and ordinary BIOS text mode.
It does not preserve arbitrary prior display state. Take a snapshot
before running; if the VM hangs, restore the snapshot.

With Open Watcom v2 installed and WATCOM/PATH configured, from the
repository root:

```sh
sh dos/build-vctx.sh
```

Copy build/dos/PALVCTX.EXE into that DOS VM, then at its DOS prompt:

```bat
PALVCTX 256
TYPE PALVCTX.TXT
```

The screen may go blank during the three cases. Wait for the DOS
prompt; do not switch tasks/modes during the test. PALVCTX.TXT in
the working directory is freshly overwritten on each invocation;
the starting mode and scratch address are flushed before each case
so a stopped test may still identify its phase. Supply this log
(or, if the Watcom build fails, its complete compiler/linker output).
No Windows DRV rebuild or Standard-mode test is requested. If no
qualifying base VGA VM is available, leave this test pending.

## What it exercises

| BIOS mode | Initial CPU organization | Test scratch offset |
| --- | --- | --- |
| 03h | Color text, odd/even | FFFFh |
| 12h | 640x480x16, sequential planar | 0000h |
| 13h | 320x200x256, chain-4 | 8001h |

Each case sets the BIOS mode, checks the mode and mapping fields,
blanks the screen, and records the original memory-mapping registers
and selectors. An independent reference path selects a direct A000
mapping and writes four distinct deterministic plane patterns over
all 65536 bytes per plane, then loads known latches from address 2A35h
and restores the mapping without an aperture read.

The v0205 capture path must deliver every byte in canonical plane-major
order and return the expected four latch bytes. A reference oracle
dumps the actual latches immediately after capture to a different
known address (1234h), reads the four physical results, repairs the
oracle's bytes, then reads all four planes and compares their bytes
to the original pattern. It checks mapping restoration. It overwrites
all planes with a distinct pattern, calls the v0205 restore path, and
runs the same actual-latch and full-memory comparison. Thus the
algorithm must restore the memory including its own scratch location,
not simply return the desired image in software. The oracle necessarily
changes latches and temporarily overwrites its own known bytes; it is
a test instrument, not an additional transparency guarantee.

The pattern-backed RG_VideoStore validates captured bytes and generates
the expected restore bytes instead of allocating a 256KiB DOS buffer.
The 1025-byte workspace drives uneven transfer boundaries; native
callbacks use explicit volatile far byte accesses at A000 with 32-bit
bounds checks. The patterns check every byte but are not an exhaustive
address-line or memory stress test. In mode 12h the test also captures
standard VGA registers/DAC, changes GC8 and PEL mask, and verifies
same-mode replay with blanking held. For this initial native experiment
we deliberately do not replay different timing modes or SVGA extensions.

After each attempt (including ordinary failure paths), BIOS mode 03h
is established, saved 4000 text bytes and cursor are restored and
read back, then the log is written. A hardware hang or failed BIOS
recovery can prevent this; snapshot rollback is the safeguard.

## Expected result

All three modes should report `Capture bytes=262144 capture=1 restore=1`,
matching four-byte expected/captured/physical latch values, and
`PASS: mode ...`. Register replay is 1 only for mode 12h; 0 for
03h/13h indicates not attempted. Text restored=03 page 0 should appear
three times; Result exit code=0. Exit 1 means a tested operation or
text restoration failed; exit 2 means a preflight/log problem.
A failure records the phase and (when available) first mismatch and
observed latch bytes. Do not interpret partial latches or zero fields
after a failed early stage as completed measurements.

## Host vs native evidence

The strict C89 host workflow test uses its own simple BIOS/I/O double
and latch model. It covers successful mode orchestration, initial
text/cursor readback, stale log replacement, Windows/argument/text
preflight refusal, BIOS refusal, wrong mapping, aliased plane, latch
dump, independent capture/restore oracle faults, restoration write
fault, register replay fault and text recovery readback fault.
It is not real DOS, an emulator, proof of actual VGA write/latch
semantics, Watcom segmented ABI validation, or proof of video
ownership. Native build and run remain pending.

v0202 PALPROBE.386 native link/Enhanced-loading check also remains
pending. The two diagnostics can be built/tested independently.
Future work: interpret native results before using this latch algorithm
in an owner transition; inventory ET4000AX extended planar mapping
and establish portable virtualization/shadow tracking and VMM/grabber
boundaries. No OEM S3 workaround or VESA dependency.
