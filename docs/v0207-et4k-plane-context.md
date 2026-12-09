# v0207 — banked physical-plane context engine and ET4000AX qualification

## Native evidence received

The user supplied a successful PALVCTX v0206 run on IBM VGA in 86Box:
handoff/evidence/v0206-ibm-vga-PALVCTX.TXT. All three modes 03h, 12h,
13h passed, each with 262144 bytes captured/restored, expected,
captured and independent physical latches all 1F,46,AD,14, mode 12h
same-mode base register/DAC replay, all three text recoveries and exit
0. This qualifies the v0206 base VGA implementation on that emulated
board, not real silicon, arbitrary guest access phases or VM switching.
The two earlier attached reports had only a usage error (no hardware
test). No successful ET4000AX physical test has yet been reported.

## Architectural result

Tseng's ET4000 Data Book (1990), sections 2.1.2, 3.2.2, 4.3
(CR36/37), 4.5 (3CD), explains the plane organization, segment
selectors and mapping configuration. Four simultaneous byte planes in
sequential access can extend beyond 64KiB per plane. The segment
selector uses individual read/write nibbles. CR36 bit 4 selects
segmented vs linear addressing; bit 5 selects the IBM-compatible vs
Tseng contiguous mapping relationship. The documented mapping motivates
this experimental extension, but does not substitute for target tests.
Reference: https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf
(printed pp. 22, 86, 136–137, 144; KEY sequence p. 102).

Use a single existing plane engine with optional window selection,
rather than duplicating the VGA memory/latch algorithm.

| Installed memory | Bytes per physical plane | 64KiB pages per plane |
| --- | ---: | ---: |
| 256 KiB | 65536 | 1 |
| 512 KiB | 131072 | 2 |
| 1024 KiB | 262144 | 4 |

The canonical memory image is still plane-major, now
plane * (pages * 65536) + plane-relative address. This is not the
v0204 packed-byte backing format; the two are not interchangeable
without a verified layout transformation. Latch scratch is a full
plane-relative address (may exceed 65535). Each window is selected
before access and transfer chunks never cross a 64KiB boundary.
The legacy public VGA routines call the same engine with no bank
callbacks: exactly the same single-window behavior, backing size,
mapping and failure semantics as the qualified v0206 path.

The common engine supports 1..16 windows per plane; the adapter
attests capacity and physical addressing separately. The select
callback must select/verify both read and write window without
aperture access; finish restores the original hardware bank selectors
before common mapping cleanup. Bank changes must not perturb latches.
Capture saves latches before reading any memory; it reselects the
scratch window for final repair even following capture failure when
the original latch image is available. Restore verifies the entire
image after all writes, including bank aliases, before final latch
replay and final non-read scratch repair. Cleanup is attempted even
after a mapping or window error; a failure is not safe to grant.

New et4k_planes.[ch] translates a plane page into 3CD read/write
nibbles, retains the exact original nibble pair, verifies every
bank change and final readback, and rejects unconfirmed KEY and
CR36[5:4] != 00. It never changes CR36/37, clock, KEY, memory timing,
DAC or display mode. The caller must already attest true ET4000AX,
known installed capacity, compatible segmented configuration and
exclusive access; plausible register readback does not prove these.
This standalone context API has no renderer cache dependency;
any caller integrating it with a renderer must invalidate banking
cache before reuse. No Windows driver or VxD is modified.

## Native qualifier

The existing PALVCTX.EXE now supports two explicit board paths:
PALVCTX 256 retains its previous base VGA test (three cases);
PALVCTX ET4K 256, PALVCTX ET4K 512 or PALVCTX ET4K 1024 selects the
confirmed installed ET4000AX capacity. Do not use ET4K for W32, S3
or other hardware. This is NOT autodetection, and these commands
are destructive to VRAM/fonts/offscreen/other text pages. Use a
disposable VM snapshot in standalone DOS, no Windows/TSRs, ordinary
80x25 BIOS color text page 0. No arbitrary pre-test video-state
preservation claim: only active text and cursor are restored.

Build from repo root in the existing Open Watcom v2 environment:

```sh
sh dos/build-vctx.sh
```

Copy build/dos/PALVCTX.EXE into the disposable ET4000AX VM, then
run the command for its actual configured capacity, e.g.:

```bat
PALVCTX ET4K 512
```

The ET4K path tries 03h, 12h, 13h, then the Palettium packed BIOS
mode (2Fh for 256KiB, 2Eh for 512/1024KiB). After each BIOS mode
it blanks, explicitly enables KEY (test-only), inventories CR32-37,
SR06-07, AC16 and entry 3CD; if CR36 or the base layout is outside
the admitted subset it reports failure without changing VRAM mapping.
No extension-register replay is attempted. The BIOS mode-03 text
recovery is not a restoration of original KEY state. The ordinary
base register replay is deliberately skipped on ET4000AX until KEY,
clock and extension reset ordering have been qualified.

The independent seed/oracle includes the bank number in every pattern,
loads initial latches in page 0, and tests scratch at the final byte
of the top page, an exact page boundary (when present), and other
addresses. It directly reads every physical byte and checks latch
contents independently after capture and restore. It does not require
a contiguous 1MiB DOS allocation. Screen can remain blank for a while
with larger memories. Do not interrupt the checks. The first failed
case returns to text and stops with detailed phase/register report;
a rejection is useful evidence, not a reason to force unsupported
configuration. If hung, restore the VM snapshot.

Please provide PALVCTX.TXT (version v0207) from the ET4000AX test.
No need to rerun IBM VGA, test all capacities or rebuild a Windows
driver just now. Expected capture bytes = installed KiB * 1024,
capture=1 restore=1 for each mode if admitted, register replay=0
on ET4K (not attempted), text restored and final exit 0.

## Follow-up

Use native inventory to distinguish mutable per-mode controls from
board-fixed configuration and establish qualified clock/KEY replay
ordering. Do not assume the base VGA restore may simply run in an
arbitrary SVGA state. Still outstanding: AC and DAC unseen phases,
virtual port and aperture access tracking, safe canonical scratch
tracking and VMM/BIOS/IRQ ownership, independent VDD/grabber
protocol. PALPROBE native link/Enhanced load remains pending.
S3 OEM acceleration is still deferred; no VESA.
