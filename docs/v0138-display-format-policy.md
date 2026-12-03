# v0138 — staged Win16 display format and color policy

## Baseline

Native v0137 DOS PALPLAN passes: BIOS 12h, SEQ04=06 GC05=00 GC06=05
CRTC13=28 14=00 17=E3; all 153600 logical and 153600 physical
plane bytes, BIOS samples of all 256 tile centers; restored 03h,
exit code 0. Screenshot 640x480 matches intended 16x16 tiles and border.
User reports slow DOS graphics test (waited a minute or two); the tile
image is final, not the earlier 256-color gradient. Correctness-first
planar mapping performs repeated indexed-register operations. Later
batch plane spans and masks/latches with independent raw-pixel oracles.
No measured real-card speed claim. Keep v0136 last native Windows
baseline (1409 primary bytes free).

## Separate format semantics

Staged, host-tested, not linked into PALWIN31 yet.

| Profile | Logical renderer | GDI bits/plane | GDI planes | Color policy |
|---|---|---:|---:|---|
| INDEX8 | INDEX8 | 8 | 1 | Win3.x 256-entry dynamic system palette (20 reserved) |
| PLANAR16 | packed INDEX4 | 1 | 4 | fixed 16-color physical table |

The Windows DDI bitmap plane organization is a separate contract from
the shared renderer's logical storage format. See Norton, *Writing
Windows Device Drivers* (1992), GDI discussion of dpBitsPixel/dpPlanes:
https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf .
The new pal_display_format.[ch] describes only these two profiles and
builds a staged GDIINFO candidate; existing 8-bit candidate must be
byte-identical. The PLANAR16 candidate has sixteen colors, 1 bit per
plane and 4 planes, no RC_PALETTE or palette fields, and does not inherit
huge DDB or DIB capability bits. No new live capabilities advertised.
Candidate pen/brush counts and full GDI negotiation will be checked
against documented/observed native behavior before activation.

A fixed-16 color model requires exactly 16 provider-owned RGB entries
in raw index order. Reuse RG_ColorModel table lookup and nearest-color
matching rather than create a second RGB conversion engine. Translate
literal 0x00BBGGRR into canonical RGB + internal INDEX4, or reverse.
Reject dynamic palette tags/out-of-range physical pixels. This is
explicit internal color mapping, NOT an assertion of a native planar
physical-color DWORD encoding. The table may reflect verified BIOS
mapping, or a deliberate Windows palette programmed by a platform
adapter later; do not pretend the two are identical. Provider table
and entries must outlive use. No new hardware I/O or raw rendering API.

Host tests cover identical INDEX8 record, exact staged planar fields,
two independently supplied distinct 16-color tables, all 16 indices,
8192 nearest RGB samples with independent oracle, failure atomicity.
Full host suite executed; actual 16-color Windows DDI remains unsupported.
The module is intentionally absent from native build sources; no change
to working Win16 routes, except marker v0138. No native test required.
Native code budget is tight: avoid adding common/color model code to
primary without a map plan; isolate adapter-local cold routines later.

## Next sequence

1. Verify physical-color wire encoding and 4-plane single-selector DDB
   layout from DDK/native evidence. Create bounded adapter mapping and
   independent tests, then huge plane/selector mapping; do not assume
   4bpp packed DDBs equal four 1-bit planes. Bring pens/brushes,
   DRAWMODE, cursor, palette/DIB and mono mask semantics along in
   testable increments. Retain native INDEX8 and current DDI ABI.
2. Establish planar hardware lifecycle, mode, pitch, palette/DAC and
   VDD ownership. Enable an explicit experimental Win16 16-color mode
   only when the necessary DDI paths are implemented.
3. Investigate direct color on a verified DAC/BIOS. Avoid VESA.
4. Establish a second actual chipset family soon rather than optimizing
   ET4000 indefinitely. Candidate: S3 Trio64, subject to available bus
   and exact card/ROM in the user's 86Box setup; S3 data book documents
   solid fills and BitBlt (DB014-B March 1995). ET4000/W32 shares family
   code where verified and is also a potential acceleration target.
   First validate S3 mode/bank/aperture/palette with DOS probe and shared
   software rendering. Then register one accelerated primitive at a
   time, fail/fallback safely and compare exact results with software.

## Measurement policy (user clarification)

All testing so far is 86Box or host simulation. Emulator speedup is not
bare-metal speedup. Use simulated register/VRAM/command counters and
pixel equality for correctness, controlled same-VM configuration
(guest CPU/rate, VRAM, resolution, workload, emulator host/settings,
emulation speed), quiet diagnostics, repeated DOS/Windows workloads
for relative responsiveness. Record elapsed timing only as VM timing;
if emulation cannot keep speed, flag it. With real hardware, compare
same board/CPU/bus/chipset and clock, use actual timing, document card
variation. Avoid optimizing for emulator shortcuts. Do not infer actual
accelerator throughput from a single emulator run. Keep software
fallbacks for unsupported operations; acceleration only when verified
and with synchronization before CPU VRAM access. No new timing claim
in this patch.

Retain explicit v0133 Paintbrush drag backlog (actual pixels lag mouse
versus fast MS VGA; neither maintains dashed outline). Portable
block/mask improvement later with equivalent workloads, no fake
outline fix. Retain v0137 planar scalar-I/O performance backlog.
