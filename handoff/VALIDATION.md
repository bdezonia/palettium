# Validation evidence — v0133 handoff

The initial v0119 verification section below is historical; see the final v0133 section for the current checkpoint.

## Fresh source verification in this handoff

- Uploaded ZIP integrity PASS (458 original entries).
- `sha256sum -c checksums/CHECKSUMS-v0119.sha256`: all 8 entries OK.
- Extracted source compared byte-for-byte with original ZIP; no differences.
- Host `make -f makefiles/Makefile clean` then `make -f makefiles/Makefile test-all`: initial invocation was interrupted by the execution tool timeout late in the suite; reran complete test-all target, exit 0, 114 lines starting with PASS, including final main/all-standalone PASS. Log is `evidence/host-test-all.log`. This is a successful complete run from the initially cleaned tree, with some already-built targets reused on rerun, not a claim of one uninterrupted clean build.
- No Open Watcom or 86Box in this environment. No new native compile/run or sanitizer run in this handoff. Earlier checkpoint docs report sanitizer results; host suite does not prove native execution.

## User runtime confirmations

These are smoke tests of the working 256-color Windows driver, not tests of all ten formats natively. Source milestone documentation was written before the user's runtime replies. Logs supplied by user are copied verbatim here. Times in filenames are retained as supplied (UTC convention).

| Version | Evidence file in evidence/ | User result |
|---|---|---|
| v0110 | v0110-PALBOOT-20261201-074806.TXT; v0110-BARRY4.BMP | Colored Paint text works, red on black; large BMP export and drawing baseline |
| v0111 | v0111-PALBOOT-20261201-230453.TXT | Native per-surface dispatch smoke test |
| v0112 | v0112-PALBOOT-20261201-231748.TXT | Generalization working; spray-can white on black draws nothing, defer |
| v0113 | v0113-PALBOOT-20261201-232958.TXT | Things look good |
| v0114 | v0114-PALBOOT-20261201-234046.TXT | Looks good |
| v0115 | v0115-PALBOOT-20261201-234840.TXT | Looks good |
| v0116 | v0116-PALBOOT-20261201-235755.TXT | Cursor works well |
| v0117 | user console output in conversation, reproduced below | Host-only color model test passes; no native change |
| v0118 | v0118-PALBOOT-20261202-001544.TXT | Things look good |
| v0119 | v0119-PALBOOT-20261202-003135.TXT | Things look good; user pauses |

v0117 user command `make -f makefiles/Makefile.colorformats test` output:

```
PASS: 1052526 explicit color translations; all ten formats, 100 pairs, palette ownership, exhaustive 16-bit words, alpha/padding and failure atomicity
```

User also saw future-mtime/clock-skew warnings after UTC ZIP extraction; subsequent patches instructed `unzip -o -DD`.

## Latest native log highlights

v0119 log: ENABLE0 OK / RETURN=0001, enhanced route mode 0002, mode 002E verified, GDIINFO dimensions 0280 x 01E0, gate VRAM 0200, successful hook. Pattern transfer `DRAW BLT 0008 0001 00E2 0000 00FF FFFE`. Colored drawing and text recorded. `TEXT FAIL REASON=0004` remains. Repaint disables/enables both 0054, hook remove status 0001. Cursor accepts 0049 (73), rejects 0000, mask mismatches 0000. PERF PIXEL=0000, not a targeted spray test. BIOS RESTORE REQUEST=0003 and RETURN. No DOS switching exercised in this log (BG/FG zero). Native smoke pass based on user visual observation plus log, not evidence of every possible operation.

## Host test highlights (fresh handoff log)

- 917,504 full-width ROP3 and 57,344 ROP2 comparisons.
- 1,048,576 exhaustive byte ROP3 comparisons.
- 25,600 full-width solid ROP3 and 25,600 tiled ROP3 bitmap cases; 640 patterned geometry cases.
- 12,003 independent text cases, exact font reads/run dispatch and clipping.
- 1,052,526 explicit color translations (all 100 format pairs, exhaustive 16-bit words).
- 51,200 translated solid/tiled ROP3 transfers; 18,432 mixed mono solid/tiled and 576 binary transfers.
- Existing Win16 wrapper, huge bitmap, palette, cursor/mailbox, VDD/host activation, native-shaped text, brush, control, DIB and audit-checker tests pass.

See full log for exact output and individual source test files for methodology. PASS count is a count of printed messages, not count of independent test cases. Historical tests may print their original milestone identifiers. Prior native Standard tests predate the generalization; a v0119 Standard regression may be appropriate at the next major release, but routine shared-renderer tests should remain Enhanced only.

## v0120 native follow-up

User reports normal drawing, noticeably faster flood fill (still slower than MS VGA), and no spray dots after prolonged white/red spray on black. Evidence: `evidence/v0120-PALBOOT-20261202-063228.TXT`. Enhanced mode, PixelTrace on; 1 screen Pixel read, 0 writes to any target, 480 screen ScanLR calls, no point failures; no cursor rejects/mismatches, normal shutdown. v0120 retained as working baseline for this scope. v0121 changes only the polygonal capability word and adds a public GDI probe; native result pending.

## v0121 native follow-up

`evidence/v0121-PALBOOT-20261202-072728.TXT` (Paint) and
`evidence/v0121-PALPIX-DRIVER.TXT` (separate public API test session) both
report corrected polygonal word 000A, zero cursor rejects/mismatches and
normal shutdown. Paint still issues zero Pixel writes. PALPIX issues four
successful writes and ten successful reads, on ordinary and huge 8bpp DDBs;
red F9, white FF, untouched neighbor 00 and single-pixel PatBlt FF all read
back correctly. Public API dialog text not supplied. v0122 adds optional
aggregate geometry trace without changing raster behavior. Host test-all
PASS (125 PASS messages); native validation pending.

## v0122 link failure / v0123 recovery

User reports native E2021 `_TEXT` exceeds 64k by 866 bytes. v0122 never
reached runtime. v0123 relocates diagnostic code to a second segment with
explicit far interfaces and keeps the compact model. Host Win16 text-entry,
operation-profile and unified hook/activation tests pass. Native link,
segment map and Enhanced runtime pending. Keep v0121 as runtime fallback.

## v0123 native / v0124 candidate

Native map and two Enhanced A/B logs in evidence/: primary code 64070
bytes; second code segment 3177 bytes; DGROUP 24340 bytes. KERNEL-only
imports. Both profiles enabled; 608 successful E2 screen<-mono transfers
only in spray session, zero dropped signatures. PBRUSH NE analysis links
E2 to a mono mask drawn with DKGRAY_BRUSH. Host reproduction fails on v0123
and passes with v0124 preserving gray coverage (16/64 for RGB 64,64,64).
Full host suite and subsequent targeted grayscale/object tests pass;
native v0124 link and spray confirmation pending. v0123 remains diagnostic
baseline, v0121 is fallback. See docs/v0124-mono-brush-dither.md.

## v0124 native follow-up / v0125 layout candidate

Native v0124 link and Enhanced Paintbrush spray pass. Saved BMP contains
colored spray; comparison to original VGA shows comparable deterministic
stipple deposits, not exact pixel identity. Evidence includes both BMPs,
map and boot log. Screen E2 338 and memory E2 4 successful, no dropped
operation signatures, zero cursor rejects/mismatches, clean shutdown.
Primary code 64402 bytes (1134 free), second code 3177, DGROUP 24404.
Treat v0124 as the runtime fallback. v0125 changes diagnostic placement
and adds map auditing only; new native segment sizes/runtime pending.


## v0125 native follow-up / v0126 candidate

Native Enhanced v0125: primary 61446 bytes (4090 free), secondary 6547,
DGROUP 24404. KERNEL-only imports. Evidence in v0125 boot log and map.
All 1743 profiled BitBlt, 1564 Output and 125 DIB calls recorded success.
83 E2 transfers (78 screen, 5 memory). No dropped operation signatures.
103 control trace events, all return 1; mask trace 192 events, 206 dropped
at deliberate cap. Zero cursor rejects/mismatches, balanced repaint
counters, BIOS restore returned. Visual appearance not independently
confirmed in this run. Six reason-4 text entries match documented empty
non-opaque no-output sentinel. v0126 preserves sentinel and suppresses
misleading failure log, hoists invariant ScanLR work across all formats.
Targeted GDI/text suite PASS (35 messages, 46080 independent scan cases).
Native v0126 build, runtime and speed pending. v0125 native baseline;
v0124 previously visual-validated fallback.

## v0126 native follow-up / v0127 read-through candidate

Native Enhanced v0126, all optional rendering diagnostics off: 2218
ScanLR calls with zero reported failures, 1658 scanline Output, 2287
BitBlt, 1345 text. No reason-4 warnings, zero cursor rejects or mask
mismatches, balanced repaint counts, BIOS restoration returned. Cursor
50 scan batches, 351 deferrals, 599 overlap hides (session-wide). Native
map primary 61478 bytes (4058 free), secondary 6547, DGROUP 24404.
No user timing or visible flicker result supplied; do not infer speedup
from counts. v0126 is the current native log/link baseline.

v0127 read-only ScanLR on screen uses saved-under cursor values at
covered pixels, never hides/shows a stationary cursor during the scan.
Unchanged normal scan for memory DDBs; writes still use exclusion.
322560 searches with real compositor across ten formats, two storage
routes, clipped/offscreen positions and all four styles, exact callback
counts and unchanged composed/restored raster; separate foreign-device
checks. Actual export wrapper tests verify zero cursor writes on searches
through an opaque cursor, including invalid style and misses. Full host
suite PASS (137 PASS messages). Native build, cursor/paint behavior and
performance pending. See docs/v0127-cursor-readthrough.md.

## v0127 native follow-up / v0128 text candidate

User reports slightly faster fills and normal cursor behavior. Native
Enhanced v0127 with optional traces disabled: 10926 screen ScanLR calls,
zero failures, 3736 scanline Output, 3456 BitBlt, 1555 text, zero cursor
rejects/mask mismatches or text failure warnings, balanced repaint counts
and BIOS restoration returned. Huge bitmap 1024x1024x8, 64 rows per
selector, zero inter-selector padding. Session counters are not a timing
comparison; the workload differs from v0126. Map primary 62068 bytes
(3468 free), secondary 6547, DGROUP 24404. Native evidence included.
v0127 is stable fallback.

v0128 caches source column-byte base and destination row offset during
clipped glyph traversal. Default software glyph spans dispatch directly
to the existing storage row accelerator or scalar raw put; explicit
fill/pixel overrides retain original dispatch. All ten formats. No
public API, DDI, interrupt or storage layout change. Full host suite
exit 0 (137 PASS messages), 12003 independent text cases with exact
font reads, callback reads/writes, guards, clipping and override counts.
Native linking and performance not tested. See docs/v0128-text-row-dispatch.md.

## v0128 native follow-up / v0129 bulk-copy candidate

User reports much snappier File Manager text, better than acceptable
text repeat in Write and Notepad, and uncertain slight improvement in
menu drop-downs. Enhanced-mode log: 3576 text, 6472 BitBlt calls, no
text failure warnings, cursor rejects or mask mismatches, balanced
repaint enable/disable (224 each), BIOS restoration returned. No
ScanLR or Pixel calls in this workload. Not a timing benchmark.
Native primary code 62418 bytes (3118 free), secondary 6547, DGROUP
24404; KERNEL-only imports. Evidence included. v0128 is stable fallback.

v0129 generalizes raw byte-row BitBlt to all seven byte-aligned formats,
with specialized callback-to-callback COPY. Packed formats retain the
existing fallback. No API, adapter, hardware override or memory-layout
changes. Host full suite exit 0 (139 PASS messages); 6720 new byte-row
comparisons, 80000-byte cross-64KiB overlap test, existing INDEX8 exact
I/O tests. ASan/UBSan BitBlt test exit 0. Native build, runtime and
performance not yet validated.

## v0129 native follow-up / v0130 huge bitmap mapping candidate

User reports File Manager/page scrolling in Notepad and Write good,
line-by-line arrow scrolling slow, desktop window movement noticeably
improved. Paint selection creation slightly slow, dragging/placing
75x75 difficult and 300x300 practically unusable. No visual corruption
reported. Enhanced log: 6874 BitBlt, 3975 text, 3988 screen Pixel writes,
139 small mono Pixel reads, no point failures, 4539 scanline Output,
zero ScanLR, cursor rejects/mask mismatches zero, repaint disable/enable
253 each, BIOS restore returned. 474x247x8 huge DDB, 138 rows/selector,
124 bytes of inter-selector padding. Optional traces off; no per-call
size/ROP or timing evidence for selection drag. Primary 62778 bytes
(2758 free), secondary 6547, DGROUP 24404, KERNEL-only imports. Native
v0129 stable fallback for functional behavior.

v0130 caches the logical segment window per prepared bitmap operand in
Win16 adapter. One quotient per cache miss, none per hit; same validated
bounds and physical offsets. 3437852 address comparisons across five
layouts, forward/reverse and arbitrary jumps, independent contexts,
rebind and invalid offset checks; full host suite 140 PASS messages.
Native compile, timing and actual impact on drag pending. Existing
OpTrace can isolate slow workloads if required; no new trace or shared
renderer changes. See docs/v0130-huge-bitmap-window.md.

## v0130 native follow-up / v0131 block storage candidate

User reports little improvement in selection drag; moving outline does not
really show, placement takes seconds. Enhanced v0130 log with optional
traces off: 1334 BitBlt, 559 text, 2908 screen Pixel writes, 62 mono
Pixel reads, 5606 scanline Output, no point failures, zero cursor rejects
and mask mismatches, balanced repaint counts, normal BIOS restore.
600x400x8 huge DDB with 109 rows per selector, 136 padding bytes.
Primary 62864 bytes (2672 free), secondary 6547, DGROUP 24404. Native
v0130 functional baseline, performance/outline issues unresolved.

v0131 optional block hooks, same-format byte-row binary blit dispatch,
ET4000 aperture splits and Win16 DDB logical selector spans. Full host
suite 148 PASS messages; shared BitBlt sanitizer run 7 more PASS.
300x300 COPY exact 900 logical block reads/writes vs 90000 byte
reads/writes; not a timing measurement. Native link/runtime pending.
No new outline fix. See docs/v0131-block-storage.md.

## v0131 native follow-up / v0132 mask rows candidate

Native v0131 builds: primary 64403 bytes (1133 free), secondary 6547,
DGROUP 24412, KERNEL-only imports. Initial duplicate boot log was old
log file, not stale installed driver (user clarification). Corrected log
20261202-214851 and profiled 20261202-215559 preserved with map. User
reports lasso still very slow; rectangle selection may be a bit better.
No point failures, cursor rejects/mismatches, balanced repaint and clean
shutdown. Profile has 1757 BitBlt, 3220 scanline Output; no dropped
signatures. 19 mixed 22, 3 mixed E2, 927 long (>128) mono COPY spans,
194 PATINVERT (192 screen). Counts are session totals not timing evidence.

v0132 adds packed INDEX1/2/4 byte-row fills and binary mixed mono/color
row optimization in common renderer; retains custom pixel override,
same-format block operations and nonuniform ternary paths. Host test-all
149 PASS, mono sanitizer suite passed. New 300x300 exact traffic test
and existing exhaustive mono/color ROP matrix pass. Build marker emitted
in native boot trace. Native link and runtime/performance pending;
primary segment headroom is tight. Outline issue still unresolved.
See docs/v0132-mask-rows.md.

## v0132 native link blocker / v0133 lifecycle placement

User reports segment overflow linking v0132 (exact size not supplied).
v0131 remains last native-linked and functional baseline. v0133 moves cold
Win16 startup/shutdown orchestration to PALINIT_TEXT in traced builds,
retains near renderer/callback interfaces and original exported wrappers.
Full host suite 150 PASS messages, including unified mocked lifecycle and
required cold section map audit. Native link/headroom/far calls and mask
performance pending. No renderer changes relative to v0132.
See docs/v0133-lifecycle-segments.md.


## v0133 native acceptance / VGA comparison (December 2, 2026)

The new native boot log starts with `PALETTIUM BUILD v0133`. Enhanced
mode, runtime 2, 512 KiB ET4000AX, 640x480x8, quiet optional tracing.
User reports selecting works fine; actual selected pixels follow the
mouse but lag somewhat. Lasso/rectangle select and paste/place are now
usable. Native startup, hook installation/removal and BIOS restoration
passed; 2591 BitBlt, 4926 scanline Output, 404 polyline, 708 text, 5070
screen Pixel writes, 221 mono Pixel reads, 2074 cursor movements. All
point failure counts zero, cursor rejects/mask mismatches zero, repaint
disables/enables both 85. 600x400x8 huge DDB, 109 rows/selector, 136
bytes inter-selector padding. No new Standard-mode test.

Map `_TEXT` 0xF87D = 63613 bytes, 1923 free. Physical segment 2 extent
0x22FD = 8957 bytes (PALINIT_TEXT 0x96A, PALDIAG_TEXT 0x17BB,
PALHOOK_CODE 0x1D7, one alignment byte). DGROUP 0x5F72 = 24434.
KERNEL-only imports. Native link blocker resolved. Original full host
suite 150 PASS messages (preserved as evidence/v0133-original-host-tests.log).

Final user VGA.DRV comparison on black pencil marks on a white canvas:
Microsoft VGA does NOT maintain a dashed outline while dragging either.
Actual image pixels move rapidly, never fall behind, and are easy to
place. Palettium is usable but still slower. Do not classify the missing
outline alone as a defect; the persistent speed gap is an explicit
future requirement, not a current blocker. Qualitative comparison, not
a controlled timing measurement. No new VGA log or screenshot supplied.

Current baseline v0133. Native evidence: `evidence/v0133-PALBOOT-20261202-222704.TXT`
and `evidence/v0133-PALWIN31.map`.

## Handoff verification (current package)

- Original source archive 522 members; v0133 historical manifest passed before
  documentation updates. Every present final patch file from v0120–v0133 matched
  the corresponding latest patch byte-for-byte (102 of 111 paths); nine
  historical maps absent from source ZIP restored from patches. No implementation
  edits in this handoff. Earlier evidence restored from v0119 full snapshot.
- Fresh clean host test-all interrupted by tool timeout during later compilation
  after 106 PASS messages. Complete rerun with `make -f makefiles/Makefile -j4
  test-all` reused built objects and completed exit 0, 150 PASS messages.
  See evidence/v0133-handoff-clean.log, v0133-handoff-tests.log and
  v0133-handoff-tests-rerun.log. Not one uninterrupted clean build.
- Current map audit with --require-init --require-diag --require-hook: PASS,
  expected <4 KiB primary headroom warning. See evidence/v0133-map-audit.log.
- No native toolchain/VM run performed by assistant. User's supplied log/map
  are native validation evidence; VGA comparison is the user's qualitative report.
- `handoff/PACKAGE-SHA256.sha256` verifies all packaged files except itself.
  Historical patch manifests retain original patch digests, not current tree
  digests. Documentation updates in this snapshot are intentional.

## v0134 capability candidate (native pending)

Original v0133 snapshot package manifest verified on extraction. New
ET4000 mode 30h candidate 800x600x8 is explicit-only, requires sufficient
VRAM and platform query approval; Windows mode selection and activation
remain unchanged. Clean full host test-all exit 0, 151 PASS messages;
new test exercises refusal without query/insufficient capacity/veto,
all 480000 visible bytes in eight mock banks, physical bank signatures,
untouched tail and shutdown. Existing preferred modes unchanged.
DOS source additionally passes C89 syntax check with minimal mock DOS
headers (not a DOS build or runtime test). v0133 supplied map re-audited:
63613 primary bytes, 1923 free; secondary 8957, 56579 free. No Watcom or
86Box available here. New map, real BIOS/register/readback/visual result
and Windows Enhanced regression pending. See docs/v0134-native-mode-probe.md.
Native fallback remains v0133. Retain performance backlog unchanged.

## v0135 DOS evidence-capture candidate

User requested Q-only graphics exit for 86Box screenshots and copyable
diagnostics. ET4KTEST now logs to fresh ET4KTEST.TXT in the current
directory, flushes before mode attempt and during graphics wait, ignores
other keys/extended scan codes and closes after Q/q or failure. The
Windows build marker is v0135; no Windows behavior or mode gate changes.
Clean full host suite exit 0, 152 PASS messages, including DOS-mock
keyboard, file and hardware refusal/readback tests. Native run pending;
v0133 remains the last native validated fallback.

## Native confirmation v0134/v0135 (December 2, 2026 local)

User performed Windows Enhanced smoke using v0134 intentionally;
v0135 changes DOS test behavior and only the Win16 build marker.
PALETTIUM BUILD v0134, 512 KiB, mode 2Eh, GDIINFO 640x480,
Enable success, zero point failures and cursor rejects/mismatches,
repaint counters balanced (73), hook removed and BIOS restored.
Primary 63659 bytes (1877 free), secondary 8957 (56579 free),
DGROUP 24434, KERNEL-only imports. Native evidence and map audit:
evidence/v0134-PALBOOT-20261203-045054.TXT,
evidence/v0134-PALWIN31-20261203-045121.map,
evidence/v0134-native-map-audit.log.

DOS v0135 mode 30h test passed in same reference configuration;
ET4KTEST.TXT reports V8.01X ROM hint, full 480000-byte readback,
BIOS mode request and actual 30h, restored 03h, exit code 0. The
800x600 screenshot shows the expected gradient wrap, crosshair,
diagonals and borders without apparent geometry or banking corruption.
Evidence: evidence/v0135-ET4KTEST.TXT and
evidence/v0135-ET4KTEST-800x600.webp. Native Windows mode 30h is NOT
validated by this test.

## v0136 candidate

Explicit Experimental800=1 mode 30h trial for combined Win16 driver;
separate authorization, existing exact reference OEM gates, same
profile plan at advertisement and activation. Default unchanged;
no renderer/performance changes. Full clean host test-all exit 0
(155 PASS messages), full rerun after final diagnostic log additions.
Native Watcom map and Enhanced 800x600 startup/shutdown pending.
See docs/v0136-win31-mode800.md. v0134 last tested Windows fallback.

## v0136 native follow-up

Reference 512 KiB ET4000AX, Enhanced, BIOS 30h; user reports desktop
looks good and works well, screenshot 800x600. Log GDIINFO and PDEVICE
800x600, pitch 800, zero point failures, cursor rejects and mask
mismatches, balanced repaint 136/136, hook removal and restore. Separate
switch log records three BG/FG events and recoveries, three successful
repaint returns, 78/78 permissions, zero failures/rejects/mismatches,
normal shutdown. User asked to continue; no separate explicit visual
confirmation of switch returns. Native map 64127 primary (1409 free),
9093 secondary (56443 free), DGROUP 24604, KERNEL-only imports.
Windows Setup description is installation metadata; no mode mismatch.
Evidence: v0136-PALBOOT-20261203-051204.TXT,
v0136-PALBOOT-20261203-051744.TXT, v0136-PALWIN31-20261203-051311.map,
v0136-desktop-800x600.png, v0136-native-map-audit.log.

## v0137 planar candidate

Generic planar VGA four-plane storage provider maps logical packed INDEX4
without changes to shared renderer. DOS PALPLAN mode 12h probe only,
explicit VRAM, independent plane and logical byte checks, BIOS tile
readback and Q-only screenshot wait, PALPLAN.TXT. Full clean host suite
exit 0, 157 PASS messages; C89 syntax and simulated DOS execution,
not native Watcom/VM evidence. Native DOS pending. Windows behavior
unchanged except marker, no routine rebuild or repeat. v0136 native
fallback. See docs/v0137-planar4.md.

## v0137 native DOS follow-up

PALPLAN mode 12h native test on reference ET4000AX 512 KiB: expected
SEQ/GC/CRTC layout, full logical and physical plane readbacks (153600
bytes each), 256 BIOS tile samples pass, text restore 03h, exit 0.
User reports slow test and thought tiled chart was an intermediate
stage; screenshot is the exact intended final 640x480 chart. Preserve
scalar planar access performance backlog. Evidence:
evidence/v0137-PALPLAN.TXT and evidence/v0137-planar-chart.png.
No Win16 planar activation yet. Native Windows baseline v0136.

## v0138 staged display policy

Separate logical INDEX4 from GDI 1 bit x 4 planes; fixed 16-color model
using provider table and shared RG_ColorModel. INDEX8 candidate remains
byte-identical; planar GDIINFO not advertised natively. Full clean
test-all exit 0, 158 PASS messages (8192 independent fixed16 RGB
sample comparisons among new checks). Windows build marker updated only;
no native retest required. User emphasized emulator timing is not real
hardware timing; preserve the explicit measurement policy and S3
accelerated backend milestone. See docs/v0138-display-format-policy.md.

## v0139 staged planar memory DDB

Separate host-only four-plane memory bitmap provider, using historical
DDK small plane-sequential and huge row-interleaved layout diagrams.
Native layout not yet verified. Five geometries: 413904 raw address
checks in all, independent bit-plane memory oracle, positive and
negative header tests, odd-width tail bits and selector padding,
including full 64 KiB segment and selector overflow. Full clean
host test-all exit 0, 164 PASS messages. Existing live 1/8bpp
paths unchanged; build marker only, no additional native code
or native test required. See docs/v0139-planar-ddb.md and
evidence/v0139-host-test-all.log. Native fallback v0136.

## v0140 Win16 reference diagnostic

Standalone PALVGA.EXE source and Watcom build script. Reports public
GetDeviceCaps, nearest RGB, small 19x3 DDB public metadata and raw
GetBitmapBits bytes, large 640x480 bitmap readback and crops across
staged v0139 selector boundaries. No private DDI inspection or hardware
access. C:\PALVGA.TXT report refreshed on run; native VGA.DRV Enhanced
test pending. Actual probe source simulated with successful, refusal,
short-copy, RGB difference and allocation-failure cases, cleanup.
Full clean host test-all exit 0, 165 PASS messages. No Watcom toolchain
available here. Native driver behavior unchanged except marker, no
native driver repeat. See docs/v0140-vga-reference-probe.md.

## v0140 native VGA reference / v0141 reconciliation

User supplied PALVGA.TXT: genuine v0140, VGA.DRV, 00000C29 Enhanced,
640x480, four 1-bit planes and 16 colors. All nearest colors exact,
SMALL PASS, HUGE PASS, RESULT PASS. Raw public transfer evidence
proves row-interleaved public layout; 285 decoded pixels all match
one reference table, whereas v0139 plane-sequential assumption
mismatches 274. 513 public RGB reads match. Actual private DDI layout
remains a candidate; corrected staged small storage to row interleave.
Added fixed16 reference table (not BIOS palette) and driver-defined
candidate nibble PCOLOR ColorInfo/draw-color marshal; 256 pairs pass.
Full clean host test-all exit 0, 166 PASS messages. Native driver
unchanged apart from marker; no rebuild/retest required. Next native
DOS palette/attribute map test. Evidence: v0140-PALVGA.TXT,
v0141-host-test-all.log; docs/v0141-vga-reference-colors.md.

## v0142 explicit planar fixed16 palette

Move observed v0141 reference palette into shared semantic module.
Generic VGA palette programmer uses caller-owned port callbacks,
identity attribute mapping, standard 6-bit DAC components and mask,
restores PAS=1 and verifies readback. Optional PALPLAN 512 PALETTE
compact chart, 16 BIOS centers and repeated register verification;
existing full-memory probe remains. Host DOS mock covers independent
AC/DAC register model, mono/color status ports, injected mapping,
DAC/mask/mode errors, drift and restore. Full clean host test-all
exit 0, 166 PASS messages (expanded mock test). Native DOS test pending,
Watcom unavailable here. Native Windows unchanged except marker.
See docs/v0142-planar-palette.md and evidence/v0142-host-test-all.log.

## v0142 native DOS palette / v0143 planar hardware lifecycle

User native corrected report PALETTIUM PALPLAN BUILD v0142, 512 KiB
PALETTE test, correct mode 12h layout, AC10=01 AC12=0F AC14=00
DACMASK=FF and all 16 identity entries and 48 DAC values. All 16 BIOS
tile centers pass; palette unchanged; restore 03h, exit 0. Screenshot
640x480 matches chart, all 16 sampled RGB centers as expected for
6-bit DAC expansion. First attachment was stale v0137, not counted.
Evidence: v0142-PALPLAN.TXT, v0142-palette-chart.png.
v0143 composes the proven primitives via generic RG_Hardware mode-12
backend, host-only, not linked into PALWIN31 or PALPLAN. Full clean
host test-all exit 0, 174 PASS messages; successful lifecycle and seven
injected rollback cases, fixed palette gate, bounds and physical plane
oracle. Native driver unchanged except marker. No native repeat
required. See docs/v0143-planar-hardware.md, HANDOFF-v0143.md and
evidence/v0143-host-test-all.log.

## v0144 staged planar screen admission

Separate host-only planar screen candidate on actual v0143 generic
RG_Hardware backend over independent DOS mock. Same private 20-byte
PDEVICE ABI with bpp=4 and logical pitch320, old native validator still
rejects it; GDIINFO 1x4 candidate never advertised. Atomic publication,
wrong negotiated format and failed commit rollback, token guards,
16 fixed ColorInfo values, 4096 ROP2 combinations and ScanLR. Full clean
test-all exit 0, 175 PASS messages. Native driver unchanged except
marker, no rebuild/retest required. See docs/v0144-planar-screen.md,
HANDOFF-v0144.md, evidence/v0144-host-test-all.log.

## v0145 staged planar screen/DDB/mono target integration

Original v0144 ZIP integrity and PACKAGE-SHA256 verified. v0145
connects actual staged mode-12 screen, candidate planar memory DDB
and mono memory providers through private validated target resolver.
13824 independent ROP3 destination pixel comparisons, full raw
small-buffer comparison, huge planar and mono selector crossings,
clipping, overlap, refusal and token guards. Clean host full suite
exit 0, 176 PASS messages; after adding final negative tests, full
test-all rerun (existing objects reused) also exit 0, 176 PASS.
Targeted ASan/UBSan run initially failed at LeakSanitizer exit
because this environment runs under ptrace; rerun with leak detection
disabled and halt-on-error UBSan passed both integration and lifecycle
tests. No native Watcom build or VM test, and no new native linkage
except the same-width marker. Native fallback v0136 unchanged.
See docs/v0145-planar-targets.md and evidence/v0145-* logs.

## v0146 staged planar objects and Output

Fixed16 cached physical pens and brushes, all 256 grayscale mono
dither populations, six hatches, owned 8x8 mono and planar DDB tiles,
DRAWMODE prefix, patterned transfer and geometry routing integrated
with existing v0145 resolver. 27648 independent ROP3 comparisons
across two tiles, all nine target pairs and all 256 truths; full raw
memory and object cache checks. Ternary overlap across huge selector
boundary, clipped rectangle/scanline/polyline, transparent hatch,
dark-gray PATCOPY and atomic refusal. Clean full host suite exit 0,
177 PASS messages; final test-all rerun also exit 0, 177 PASS.
Targeted ASan/UBSan passed with leak detection disabled (ptrace
limitation established in v0145). No native linkage, mode or
capability change beyond same-width build marker, no native retest.
See docs/v0146-planar-objects.md and evidence/v0146-* logs.

## v0147 DDI consolidation

User requests elegance rather than parallel depth-specific drivers.
Staged planar object/target pair renamed and replaced by a single
profile-aware DDI adapter (old four files removed, see removal list).
Native INDEX8 tile and dither mechanisms now shared with both profiles.
Existing native-shaped BitBlt/Output/brush/E2 tests pass. Previous
planar regressions retained; same adapter additionally exercises
INDEX8 41472 independent ROP3 comparisons (raw and two tile depths),
512 palette/mono realization parity cases, packed huge overlap,
geometry and refusal. Corrected small DDB per-case raw bank comparisons
to actual selectors. Clean full host suite exit 0, 178 PASS messages.
Targeted ASan/UBSan pass with leak detection disabled (ptrace).
Native build source changed; no Watcom available here. Native map,
KERNEL-only import and Enhanced runtime smoke test pending; v0136
fallback. Do not resume separate planar features before migrating
native dispatch. See docs/v0147-ddi-consolidation.md.


## v0147 native follow-up

User tested v0147 in Enhanced mode 30h, 800x600x256 on 512 KiB
ET4000AX. Correct marker, normal restore, zero point failures,
zero cursor rejects/mismatches, balanced repaint counts. User further
tested the apparent Paintbrush lasso artifact and confirmed it is
standard Windows behavior; no driver defect or workaround.
Actual map: 64539 bytes primary (997 free), 9093 secondary,
24604 DGROUP; KERNEL-only imports. Evidence v0147-PALBOOT-*,
v0147-PALWIN31-*, v0147-paint-lasso.png, v0147-native-map-audit.log
and v0147-native-observation.txt.

## v0148 native shared object realization

Actual native RealizeObject now uses the same policy-based
logical-to-physical realization as INDEX4/INDEX8 staged adapter.
Clean host suite exit 0, 182 PASS messages. New exact cache-byte
comparisons: 2048 cases per native wrapper configuration (512 pens,
1536 brushes), including size queries, RGB and GDI logical colors,
hatch backgrounds/phase, null/hollow and atomic refusal. Prior
native pattern capture, mono dithering, Output and BitBlt tests
retained. Targeted ASan/UBSan result recorded in v0148 evidence.
Native Watcom link/map/import audit and Enhanced smoke pending.
No new mode advertisement. See docs/v0148-native-object-realization.md.


## v0149 proactive Win16 code capacity

User explicitly asked for a structural fix before the 64 KiB code
overflow. All native display C objects now use large model (-ml),
automatic 48 KiB code packing and far-call optimization; same far
data model, DDI exports, hook ABI and renderer. Compact-specific
manual placement/gateways removed. Map audit and final NE binary
audit enforce an 8 KiB minimum code reserve; synthetic tests cover
large-model names, multiple physical code segments, overlap,
oversized packs, exact reserve boundary and NE file/allocation sizes.
Clean host test-all exit 0, 184 PASS messages. Native link/map/import/
runtime pending; v0147 is validated fallback.
See docs/v0149-win16-scalable-code.md and v0149 host evidence.


## v0149 native follow-up

User reported "testing looks good". Qualitative native smoke pass;
actual runtime log, map sizes and detailed operations not supplied.
Record as user confirmation, not independently audited segment sizes.

## v0150 canonical names

Combined Win16 display driver PET4K31.DRV (formerly PALWIN31.DRV),
same internal DISPLAY identity. PALLOG.TXT common driver diagnostic.
No rendering or activation change. Clean host suite exit 0, 185 PASS
messages, including naming and log tests. Native naming smoke pending.
See docs/v0150-driver-names.md and v0150 evidence.

## v0150 native follow-up

User-supplied PALLOG.TXT and PET4K31.map confirm v0150 Enhanced mode
0030, 800x600x256 / 512 KiB, correct hook lifecycle, balanced repaint
counts, zero point failures and cursor rejects/mismatches, normal BIOS
restore. No DOS switch occurred. Actual code segments 43581 and 32901
bytes, reserves 21955 and 32635; DGROUP 24712. Map KERNEL-only imports.
See v0150 native evidence. No NE binary supplied for independent audit.

## v0151 shared target binding

Native and staged DDI targets share binding with native optimized byte
and block operations intact. Clean test-all exit 0, 189 PASS messages;
trace/no-trace native wrapper and staged INDEX4/INDEX8 tests pass.
Targeted sanitizer evidence included. Native Watcom link/NE audits and
Enhanced smoke pending. See docs/v0151-target-binding.md.

## v0151 native build follow-up

User reported Watcom E1016 at pal_ddi_bind.c:43. The structure-valued
conditional expression is replaced by if/else in v0152. No v0151
native runtime test occurred. v0150 remains the native fallback.

## v0152 host validation

Clean host test-all exit 0, 189 PASS messages. Both small and huge
callback selections covered by the native-wrapper tests; Watcom
compile and Enhanced runtime pending.

## v0152 native build follow-up

Watcom E1016 "Expecting identifier" at fast->huge, line 43. v0153
renames the two members to avoid memory-model keyword collisions.
No native runtime tests at v0151/v0152; v0150 remains fallback.

## v0153 host validation

Clean host test-all exit 0, 189 PASS messages. Additional syntax
check with huge/small replaced by reserved tokens passes, as do both
trace/no-trace callback selection tests. Actual Watcom retest pending.

## v0153 native follow-up

User reported good testing; supplied v0153 PALLOG.TXT confirms correct
Enhanced 800x600x256 mode, zero point/cursor failures, successful hook
lifecycle, balanced repaint and orderly BIOS restoration. No map
supplied. Evidence v0153-PALLOG.TXT and native observation.

## v0154 shared aliases

Clean host test-all exit 0, 193 PASS messages. Native wrapper tests
verify identical small/huge views, conflicting overlaps, adjacent
spans and staged planar physical-pitch conflict. Targeted ASan/UBSan
passes (leak detection disabled). Native Watcom map/NE and smoke pending.

## v0154 native follow-up

Supplied v0154 PALLOG.TXT confirms Enhanced 800x600x256 operation,
zero point failures and cursor mismatches, balanced repaint, hook lifecycle
and normal BIOS restoration. No map supplied. See native evidence.

## v0155 resolved BitBlt

Clean host test-all exit 0, 194 PASS messages. Common dispatch
preserves hardware blit/fill overrides, ignores unused tile and refuses
required invalid tile. Native-shaped and staged ROP matrices pass.
Targeted ASan/UBSan passes. Native Watcom link and smoke pending.

## v0156–v0159 batch

User requested fewer native test cycles. Targeted host tests passed
at each checkpoint. Final batch includes v0155 BitBlt with Output,
shared object resolution, format/ColorInfo/text color policy, bitmap
brush capture and DIB table mapping. Both profiles tested, including
65,792 text color pairs, DIB table parity, forward/reverse ColorInfo,
Output preflight and cursor exclusion. Native v0154 remains fallback;
no v0155–v0159 native evidence yet.

Final v0159 host results: clean test-all passed (198 PASS lines);
planar target and native wrapper passed ASan/UBSan. See evidence.

## v0159 native follow-up

User reports good testing. Supplied v0159 log and actual Watcom map
confirm Enhanced 800x600x256 rendering, zero point/cursor errors,
balanced repaint and orderly shutdown. Physical code reserves 17692
and 31955 bytes, DGROUP 24748. Segment audit passes. No binary supplied
for independent NE audit. User requests no routine map uploads; the
mandatory local build checks remain enabled. Request a map only for
a concrete diagnostic reason. See v0159 native evidence.

## v0160–v0162 batch

Final clean test-all exit 0 (204 PASS messages). Planar host and native
entry wrappers pass ASan/UBSan (leak detection disabled). Explicit
mode-12 planning and actual Enable/Disable route host tests pass,
including opt-in mismatch and failed activation. Actual Win16
entry sources test INDEX4 physical color, all 16 indices through
planar DDB, screen ROP3, DIB roundtrip, realized geometry, text and
cursor. Actual Watcom link and protected-mode VM startup pending.
No native claim yet. See v0162 evidence and docs for first test.

## v0162 native follow-up

Native 640x480x16 Enhanced desktop and clean exit confirmed; very
slow and Paintbrush monochrome after memory warning. RASTER=0011,
no huge bitmap capability, no DIB calls or bitmap rejects. Preserve
log and screenshot. No map requested. v0165 targets this.

## v0163–v0165 batch

Full test-all passed (210 PASS reports) after a clean full run and
expanded packed-row oracle. 32256 independent packed ROP/alignments/
overlap/clip/storage tests, native-shaped 150 KiB planar DDB across
three selectors, plane-major fill and block traffic, full raw planar
DDB oracle including odd-width and selector padding. Planar host,
native wrapper and shared blit ASan/UBSan pass (leaks disabled).
Native build/86Box retest pending.

## v0165 native regression
PASS native Enhanced large color DDBs: Paintbrush no longer warns
about memory, palette and canvas in color. Better but insufficient
speed. Program Manager icons, Paintbrush tools and warning icons
monochrome. PALLOG shows RASTER=0019, four accepted 600x400 huge
planar DDBs, PERF DIB=0. Screenshot and log in handoff/evidence.

## v0166–v0167 batch
Full clean host test-all passed (215 PASS reports). Fixed-color DIB
RGBQUAD upload/download, mono DDB, truncated table refusal, actual
DDB-to-screen color resources; palette path unchanged. Shifted packed
row block kernel oracle including 32 multi-chunk 4bpp overlap cases.
ASan/UBSan blit and native-wrapper suites passed (leak checking
disabled because execution environment does not support LSan).
Native Watcom/86Box test pending; no routine map requested.

## v0167 native regression
PASS fixed-color DIB conversion in Paintbrush and dialog resources.
Program Manager existing group icons still monochrome; suspect
saved group icon masks (not confirmed). Native brush drawing too
slow. PALLOG records 66 DIB calls, 2180 screen Pixel writes,
1327 Output scanlines, 753 cursor shows, no point/cursor failures.

## v0168–v0170 batch
Clean full host regression passed and final expanded test-all
217 PASS reports. Masked 4bpp DDB four plane reads per pixel;
VGA mode 2 independent latch model, single pixel 1 read/1 write,
640x40 fill 3200 writes, every logical mask, restored GC5/GC8.
Shared grouped cursor four packed formats, 40 clipped position
cases, overlap, transparent neighbor updates; actual VGA mock
cursor save/draw/restore traffic. Three ASan/UBSan suites passed
(cursor, VGA, native wrapper; LSan unavailable).
Native performance and VGA mode-2 runtime retest pending.

## v0170 native regression

Functional tests passed; cached monochrome group icons confirmed.
Wide brushes and selection dragging fall behind. PALLOG v0170
records 3788 scanlines, 2471 BitBlt, 2078 screen Pixel writes,
1879 cursor shows and no point failures; OP TRACE OFF. No map.

## v0171–v0173 batch

Clean full host test-all passed; final run 219 PASS reports. Actual
VGA mock and staged planar target sanitizer runs passed (ASan/UBSan,
LSan disabled). Existing all-256 ROP3 target and tile oracles retained.
New 20 shifted, multi-chunk overlap cases (five ROPs, four directions),
all 16 patterned brush ROP2 spans across 1201 pixels, absolute phase,
clipping, untouched padding and bounded physical I/O. Actual VGA
cursor test verifies half the writes for an aligned opaque cursor,
clipped sparse cursor AND/XOR, saved colors and transparent neighbors.
Native Watcom build, link audit and actual VM speed not yet tested.

## v0173 native regression

User reports fast drawing improved even with large brush; dragging
improved but still lags. Accepted as baseline and agreed to move to
S3 Trio64. Dragging parity remains a performance objective.

## v0174–v0176 batch

Full host test-all passed, 222 PASS reports. New independent mock
verifies original Trio64 identity, memory decoding, index preservation,
wrong-chip/mode refusal, BIOS/layout/bank failure recovery, aperture
bounds, block crossing, shared fill/blit and palette, shutdown/reopen.
DOS demo compiles against host stubs. S3 ASan/UBSan pass with LSan
disabled. Actual Watcom build and DOS 86Box evidence pending.

## v0176 native DOS regression

Earlier Trio32 (8810h) identification correctly refused. Original
Trio64 ID 8811h, revision 00h, 4096 KiB: native mode 69h, 640x480
packed 256-color, pitch 640, bank isolation PASS, correct color
swatches and white diagonals, BIOS text mode 03h restored.
Original logs and screenshot in handoff/evidence.

## v0177–v0179 batch

Full host test-all passed, 224 PASS reports; S3 ASan/UBSan passed
(LSan disabled). Independent engine model verifies all sixteen
binary ROPs in 96 overlapping cases, solid fill, untouched pixels,
no CPU aperture traffic on accelerated ops, software fallback,
FIFO batching, and bounded pre/post command fault/recovery. DOS
source compiles against host stubs. Native Watcom and 86Box engine
test pending with S3TEST ACCEL; expected 99 reference comparisons.

## v0179 native DOS acceleration regression

Original Trio64 ID 8811h rev00, 4096 KiB; bank isolation PASS.
Stage 4, fault=0, submitted=0, status=0400h; CR40 D1, CR50 40,
ADVFUNC 0003->0005. 258 fills, 91 blits, 2 fallbacks, 99 reference
comparisons, Engine validation PASS, restored mode 03h. Native
functional acceleration passes; physical speed still unmeasured.

## v0180–v0182 batch

S3 Standard-only candidate/session tests pass: exact profile and chip
gates, layout rollback, shared GDIINFO/PDEVICE token, palette and
screen Pixel across bank boundary, repeated start and shutdown.
S3 production Win16 source selection and host relocatable link audit
passed without ET4000/engine objects or unresolved Palettium symbols.
Full host suite passed, 226 PASS reports; native Watcom and Windows startup not tested.

## v0182 native S3 Windows Standard regression

Native log v0182-PALLOG.TXT: WinFlags 0419h, original Trio64 4 MiB
gate OK, Enable1 and Enable0 OK, native BIOS 69h, PDEVICE published,
palette OK. 63 accepted cursors, zero rejects/mask mismatches, zero
point failures, 2785 scanlines, 1432 BitBlts, 1562 Pixels; Disable
and BIOS 12h restore returned. No acceleration in this build.
Visual or speed comparisons not supplied.

## v0183–v0185 batch

Host test-all 227 PASS reports, S3 mock ASan/UBSan pass (LSan
disabled). Exact software-only fallback kept. Optional S3 engine
init, reversible startup smoke through GDI PATCOPY/SRCCOPY/XOR across
64 KiB, failure rollback and no unsafe replay, first-timeout
notification, workload count reset, shared accelerated rectangle/
scanline/same-screen blit and clipped/cross-surface software
fallback all pass. S3 source selection host link and syntax pass;
native Watcom/Windows engine test pending.

## v0185 native S3 Windows Standard engine

Native PALLOG: stage 4, fault=0, submitted=0, status=0400h;
15031 fills, 1 native same-screen blit, 113 override fallbacks.
Engine init and reversible smoke OK, Enable1/0 OK, no cursor
rejects/mismatch or point failures; BIOS restore returned.
No performance or visual comparison supplied.

## v0186–v0188 batch

228 full host PASS reports and S3 ASan/UBSan pass (LSan disabled).
Pure S3 profile gate checks both modes, refuses wrong flags, keys,
VDD/grabber, Enhanced engine request and missing live VDD selector;
failed candidates unchanged, no mode/aperture/engine traffic;
valid simulated Enhanced startup uses existing software session,
normal teardown. C89 syntax/source-selection host link pass.
Native Watcom and Enhanced OEM startup pending. No switch claims.

## v0188 native S3 Standard / Enhanced

Standard generally works, possible mouse issue reported; 66 accepts,
zero cursor rejects/mask mismatches, normal mode 12h restore.
Enhanced flags 0C29h, VDD selector 003Bh, verified BIOS 69h,
host palette/PDEVICE published and Enable0 RETURN=0001;
black screen with blinking cursor, no shutdown. Runtime trace
was disabled; post-Enable DDI call sequence unknown. No engine
or hook. OEM installer chose exact accepted VDD/grabber.

## v0189 host tests

Full test-all 229 PASS reports, including actual S3 profile gate
and shared diagnostic defaults/overrides/refusal isolation,
existing ET4000 unified profile tests and S3 source-selection
host link audit. Native build and diagnostic test pending.

## v0190 host tests

- Main and all standalone C89 host regression targets: 230 PASS reports.
- S3 strict C89 host tests, actual S3 profile options and source-selection
  link: pass. Legacy bank mode independently modelled, 5 unique banks,
  cross-aperture block I/O, register preservation, successful restoration
  and stable alias rejection/restoration. Native Standard/DOS CR6A path
  unchanged; Standard engine and timeout regressions pass.
- S3 ASan/UBSan: pass (leak checking disabled because LSan is unavailable
  under this environment's ptrace; tests do not allocate dynamically).
- Native v0189 experiment confirmed OEM control and recurrent failure with
  both cursor mailbox choices. No new runtime claim or requested native
  test for v0190: missing VDD registration/lifecycle must be resolved.
  See docs/v0190-s3-oem-contract.md and stored evidence.

## v0191 host tests

- Main and all standalone host regression targets: 234 PASS reports.
- Actual S3 session lifecycle success/failure, legacy bank isolation,
  no-aperture mode reentry, 256-entry palette restore, failure quarantine.
- Actual VDD lifecycle C bridge with mocked native thunks: eight scenarios.
- Source-level assembly ABI model and shared hook interpreter: full
  32-bit register halves, flags, segments, chain/frame preservation,
  resident state pointers and nested callback guard; exhaustive hook
  AX values. Not a native assembler, VMM emulator or VM validation.
- S3 ASan/UBSan and bridge scenarios pass (LSan unavailable under ptrace;
  no dynamic allocations).
- Native Open Watcom build/audits and one Enhanced VM trial outstanding.
  No claim of native switching, unload, desktop or performance.

## v0191 native S3 Enhanced desktop — PASS

User reports everything working. BOOTLOG(20261207-230811).TXT
and PALLOG(20261207-230813).TXT preserved under evidence.
PALLOG confirms v0191, flags 0C29h, OEM VDD discovery, hook=1,
assist AL=FFh, verified mode 69h, 0Ah registration success,
five-bank smoke OK, 0Dh return, PDEVICE publication and Enable0=1.
BOOTLOG completes Display, USER, Program Manager and TSRQuery
without reported failures. Shutdown records 123 accepted cursor
shapes, zero rejects/mask mismatches, 3548 BitBlt, 1664 text and
1546 pixel operations, all recorded point failure counters zero.
Assist released, hook removed=1, BIOS mode 03h restore returned.
Engine correctly disabled. Restore calls/errors both zero: private
mode-restore callback and DOS VM switching have not been exercised.
Next test exactly one full-screen DOS prompt round trip on unchanged
v0191 software-only configuration, without rebuilding. This is the
remaining native-only lifecycle prerequisite before Enhanced 2D
acceleration. No Standard retest or map.

## v0191 native S3 Enhanced DOS round trip — FAIL

User reports video corruption on return; screenshot and actual log
preserved under evidence/v0191-native-DOS-return*.
Startup passes, private restore callback count 1, errors 0; normal
Disable, VDD removal and BIOS restore. Geometry and palette checks
are not image integrity. Distinct evidence-based corrections in
v0192: canonical bank zero on reentry and OEM-style 0Dh recapture.

## v0192 host verification

Full test-all passes with new S3 restore/capture, nested call,
temporary loan, foreground trace and index-only live register
snapshot checks. S3 ASan/UBSan and eight VDD bridge scenarios pass.
No real VM or Watcom assembly execution claimed. One native
Enhanced DIR/EXIT round trip pending, using unchanged INI.

## v0193 — S3 Enhanced framebuffer backing

- Actual v0192 PALLOG and screenshot retained in `evidence/v0192-native-DOS-return-*`.
  User reports improved but persistent striped corruption repaired by
  moving windows. Stripe period 8 pixels; lower boundary near 128 KiB.
  Initial and first returned mode-register snapshots match; one private
  callback and recapture, zero recorded errors; normal teardown.
- v0193 host `make -f makefiles/Makefile test-all` exit 0, 234 PASS
  reports. Evidence: `evidence/v0193-host-test-all.log`.
- S3 ASan/UBSan session and ten VDD lifecycle cases passed.
  LeakSanitizer disabled due sandbox ptrace restriction; explicit
  alloc/free counts check rollback and cleanup. Evidence:
  `evidence/v0193-sanitizers-s3.log`.
- Complete simulated 300 KiB replay, 128 KiB DOS overwrite, cross-chunk
  and cross-bank background updates, repeated switches, duplicate
  events, invalid-layout quarantine, deferred palette, partial allocation
  failure and teardown tested. Actual Win16 page lock, interrupt timing
  and DOS-return behavior remain unverified here.
- Native target: unchanged Enhanced INI, S3Accel=0. Driver build and
  full-screen DOS DIR/EXIT before moving windows, repeat once if clean.
  No ordinary Standard or map upload.

## v0194 — S3 Enhanced authoritative screen shadow

- Native v0193 log and screenshot retained in
  `evidence/v0193-native-DOS-return-*`. Startup allocated all ten
  blocks and registered/captured successfully. First switch BG=FG=1,
  SCREEN SAVES=REPLAYS=0, SCREEN ERRORS=1, RESTORE CALLS=CAPTURES=0;
  second switch repeats the failure. Entire screen striped, hard reset.
  Outgoing guard/layout/capture failure disabled the private callback.
  The log cannot identify which individual outgoing check failed.
- `make -f makefiles/Makefile test-all` exit 0, 235 PASS reports,
  including actual S3 bank callback shadow integration and 11 VDD
  lifecycle scenarios. Evidence: `evidence/v0194-host-test-all.log`.
- ASan/UBSan session and all 11 bridge scenarios passed;
  LeakSanitizer disabled due sandbox ptrace restriction.
  Evidence: `evidence/v0194-sanitizers-s3.log`.
- Explicit regression case: 4001 sees both busy cursor and invalid
  layout, but no VRAM/port reads/writes or cursor claim, no mode
  poisoning. Callback recaptures mode, task defers while busy, then
  repairs full 307200-byte logical screen and resumes output.
  Transient layout and interrupted replay remain retryable.
  Actual S3 bank mock, shared fill/line/XOR overlap and offscreen
  canary pass. No physical traffic while wrong layout, no stale epoch
  replay. Native callback/VM timing and performance remain unverified.
- Native next: unchanged INI, Enhanced S3Accel=0, build and DIR/EXIT.
  No Standard test or map unless justified by a new failure.

## v0195 — registration-before-shadow-seed

- Native v0194 user reports immediate crash after splash, possible EMM386,
  no PALLOG. Exact crash site not proven. Source audit shows the shadow
  was seeded before private 0A registration, violating prior working
  order and leaving bank 4 at registration.
- v0195 restores allocation-only prepare, 0A, bank smoke, 0D,
  activation and publication. Tests explicitly reject reads before
  private registration/capture, prevent failed/interrupted seed from
  publishing callbacks, check last seed read in bank zero and
  retain all complete-frame replay tests.
- Full host suite exit 0, 235 PASS reports:
  `evidence/v0195-host-test-all.log`. All 12 native C bridge lifecycle
  scenarios and S3 ASan/UBSan passed: `evidence/v0195-sanitizers-s3.log`.
  LeakSanitizer disabled due sandbox ptrace limitation.
- Native startup and DOS return unverified. Same INI; boot first,
  only proceed to DOS if desktop works. No map/Standard repeat.

## v0196 — S3 Enhanced accelerator and authoritative shadow

- Native v0195 software Enhanced passed five DOS returns. Mode callbacks,
  captures, screen suspends/replays all 0005; restore errors, cursor and
  layout waits, retries all 0000; clean shutdown. Evidence:
  `evidence/v0195-native-DOS-return-PALLOG.TXT`.
- Full host suite exit 0, 236 PASS reports:
  `evidence/v0196-host-test-all.log`. S3 ASan/UBSan session and
  13 lifecycle scenarios pass: `evidence/v0196-sanitizers-s3.log`.
  LeakSanitizer disabled; explicit lifecycle allocation checks retained.
- All 16 ROPs, physical startup oracle refusal on wrong command,
  background rendering, complete shadow replay and rearm. Simulated
  notifications during setup and after actual CMD stop subsequent port
  accesses and replay logical XOR exactly once. Native trapping and
  timing not established by host tests.
- Native next: S3Accel=1, boot/draw/drag, DOS DIR/EXIT and repeat
  drawing. Inspect before repaint. Send PALLOG on clean exit. Software
  fallback S3Accel=0. No routine map or ET4000/Standard retest.

## v0197 — capture accelerated mode and revalidate replay

- Native v0196 software log: four clean DOS round trips, no errors.
  `evidence/v0196-native-software-PALLOG.TXT`.
- Native v0196 accelerated log: request=1, engine init/smoke OK,
  75,936 fills, seven blits, 280 fallbacks, two rearms, no engine
  faults. User reports Alt+Enter returns corrupt; all CRTC reads FF,
  SR4=04, GR4=04 despite two reported replays. Clean blind exit.
  `evidence/v0196-native-accel-DOS-return-PALLOG.TXT`.
- v0197 captures engine CRTC gate/pitch in bank zero before VDD 0D.
  Validate map after engine rearm, palette and replay before publishing.
  Two regression scenarios simulate invalid layout after rearm/final
  replay; no erroneous publication, no subsequent physical output.
- Full host suite exit 0, 236 PASS reports:
  `evidence/v0197-host-test-all.log`. S3 ASan/UBSan and 15 bridge
  lifecycle scenarios pass: `evidence/v0197-sanitizers-s3.log`.
- Native trial pending: no INI changes (S3Accel=1, RenderTrace=0).
  Boot, Alt+Enter DOS both ways, DIR/EXIT, inspect, send log.
  Recover with S3Accel=0. No map/Standard/ET4000 routine repeat.

## v0198 — callback-local acceleration restore

- Native v0197 accelerated log/screenshot in
  `evidence/v0197-native-accel-DOS-return-*`: init and smoke pass;
  MISC=EF initially, 04 after both returns, all CRTC reads FF, SR4=04,
  GR4=04; two post-engine layout errors and zero completed replays.
  User hard reset. Gate already on at startup (CR40=F1).
- OEM evidence in docs/v0198-s3-callback-engine.md: initialization
  and retained engine flag set in private callback before 0D.
- Host suite exit 0, 236 PASS reports:
  `evidence/v0198-host-test-all.log`. S3 ASan/UBSan and 17 lifecycle
  scenarios pass: `evidence/v0198-sanitizers-s3.log`.
- Tests enforce callback-local preparation, publication after full
  verified replay, flags 1/3 in ABI model, safe software fallback on
  mapping failure, timeout quarantine, explicit pending-command guard.
- Native trial pending, unchanged S3Accel=1 and RenderTrace=0.
  If recovery falls back to software, correctness does not prove
  engine works after return. Restore S3Accel=0 on corruption.

### Final v0198 native outcome

User reports v0198 still fails; no additional log/screenshot supplied.
Exact stage unknown. User agrees to stop S3 OEM-specific accelerated
switching work and move to resource/VDD/grabber independence and simpler
installation. Safe native baseline remains v0195/v0196 S3Accel=0.
No further native trial requested at this point.

## Current checkpoint (v0255, 2026-12-17)

See HISTORY-v0255.txt, HANDOFF-v0255.md, NEXT-PHASE.md, and evidence/v0255-host-test-all.log for current validation and accepted native evidence. The older sections above are historical. v0255 host suite 360 PASS, native inventory 169, native build mock only. No actual independent VDD link/Win386 VGA grant, PM access qualification, production DDI integration or new VM installation.

Fresh source-only copy of this full snapshot (no generated outputs): `make test-all` exit 0, 360 PASS lines. See evidence/v0255-clean-snapshot-test-all.log. `make native-list` gives 169 entries, byte-identical to evidence/v0255-native-list.log. These are host checks, not a Watcom build or Win386 execution.

## v0256 incremental checkpoint (2026-12-17)

Original v0255 complete package manifest verified before changes.
v0256 host test-all exit 0, 363 PASS reports. Native list 172
planned jobs; host mock orchestration PASS. Focused CPU descriptor
predicate/assembly/native transport C path passes. GCC freestanding
32-bit syntax/layout PASS with Watcom keyword stand-ins. Native
Watcom and Win386 execution not performed. No production display
or configuration changes; no new native test requested solely
for this overlay. See HANDOFF-v0256.md and evidence/v0256-host-test-all.log.

## v0257 — documented owner-based VDD route
- Host focused VGA/ET4000 register and mapping tests and complete
  make test-all exit 0 (368 PASS lines), evidence/v0257-host-test-all.log.
- GNU assembler translation checks all six new resident bus/owner page
  shims including exact service IDs, arguments and register restoration.
- Native inventory 175 planned jobs, evidence/v0257-native-list.log.
- No Watcom build, no native VMM invocation, no 86Box runtime test.

## v0258 — prune and resident context adapter
- Complete make test-all exit 0, 359 PASS lines (retired private
  selector/protocol tests removed); evidence/v0258-host-test-all.log.
- Focus event tests now use the resident bus/model for startup,
  capture/replay, reverse ownership, coalescing and unknown scratch refusal.
- 165 planned native jobs, evidence/v0258-native-list.log.
- Verified prune script exact v0257 bytes; modified file blocks all
  deletion, successful removes 25, rerun idempotent.
- GCC freestanding 32-bit C89 checks with keyword/limits.h stand-ins
  pass for changed native C. No actual Watcom or 86Box run.

## v0259 — owner physical port routing
- Complete make test-all exit 0, 363 PASS lines,
  evidence/v0259-host-test-all.log.
- VGA/ET4000 resident byte and indexed word I/O across owner
  transitions, partial DAC/AC replay, actual page-hook scratch
  invalidation and refusal before an unsafe latch write.
- Native byte audit extends to actual OUT DX,AX.
- Native inventory 165 planned jobs, evidence/v0259-native-list.log.
- GCC freestanding 32-bit C89 syntax/layout checks with stand-in
  Watcom calling-convention keyword and limits.h pass. No native
  compiler or Windows/86Box execution.

## v0260 — optional direct latch capture
- Focused current video-registers suite exit 0, 42 PASS lines;
  evidence/v0260-host-video-registers.log.
- Current separately compiled DOS workflow model: base VGA 6/6,
  ET4000 16/16, absent and destructive CR22 negative cases both
  rejected (0/6), text restored. See evidence/v0260-latchreg-host.txt.
- Native inventory 165 planned jobs, evidence/v0260-native-list.log.
  GCC freestanding 32-bit syntax check for resident context passes
  with Watcom keyword and limits.h stand-ins. No Open Watcom or
  actual DOS/Windows execution in this environment.
- Full current host make test-all exit 0, 368 PASS lines;
  evidence/v0260-host-test-all.log.

## v0261 — dynamic scratch provenance
- Native user v0260 ET4000AX 1MiB LATCHREG report preserved verbatim,
  evidence/v0260-ET4K-LATCHREG.TXT. 0/16 CR22 byte comparisons,
  all 16 selector transport and independent latch/VRAM checks PASS;
  text restored. CR22 removed from the resident route.
- Native inventory 165 planned jobs, evidence/v0261-native-list.log.
  GCC freestanding 32-bit C89 syntax check for resident context
  passed with stand-in Watcom calling convention and limits.h.
  No native v0261 compile or Windows execution in this environment.
- Full current host make test-all exit 0, 372 PASS lines,
  evidence/v0261-host-test-all.log. Actual-shaped owner mapping, bank
  changes, clean-row selection, full exhaustion, contradictory read
  and unsupported-address refusal; VGA and ET4000 models.

## v0262 — chipset-neutral resident owner map
- Focused video-registers suite (including independent base-only VDD
  compile/relocatable link) exit 0, 47 PASS lines;
  evidence/v0262-host-video-registers.log. Both real board models use
  the same Win31 adapter. Native platform assembly/entry seams are
  explicitly allowed by the separate link guard; no chipset symbols.
- Full current host make test-all exit 0, 373 PASS lines;
  evidence/v0262-host-test-all.log.
- Native inventory 169 planned jobs (not executed), including the two
  new hardware-side sources at both bit widths;
  evidence/v0262-native-list.log. Freestanding GCC 32-bit C89 syntax
  checks passed for all three changed implementation units with
  stand-in Watcom keywords and limits header; no real Watcom build or
  Windows/86Box test performed. No new physical qualification.

## v0263 — short packed bank diagnostic
- Focused PALVCTX PACKBANK host workflow exit 0, including 15
  positive/negative invocations, bounded 15,360 graphics accesses:
  evidence/v0263-packbank-test.log. The separately run candidate
  model report shows 4096/4096 baseline, 2048/2048 reads, 1024
  writes, 4096/4096 final targets and guards, text recovery;
  evidence/v0263-PACKBANK-host-model.txt. Wrong bank scale, swapped
  read/write nibbles, alias, guard corruption, invalid setup and
  capacity were rejected. This is explicitly NOT native evidence.
- Full make test-all exit 0, 374 PASS lines;
  evidence/v0263-host-test-all.log. Native inventory 169 planned
  jobs, not executed; evidence/v0263-native-list.log. No Open
  Watcom or DOS/Windows emulator available here. Production driver
  and owner-map unchanged. Requested single native PACKBANK run.

## v0264 — qualified packed physical owner reachability
- Native supplied v0263 ET4000AX 1MiB PACKBANK report preserved
  verbatim (SHA256 03247c6991bde06589187bf043764b9af69d23f8b40b2b522c70e523fd1bdc04),
  evidence/v0263-ET4K-PACKBANK.TXT. Mode 2E, all 16 banks,
  baseline 4096/4096, reads 2048/2048, writes 1024/1024, target and
  guards 4096/4096, mapping controls and text recovery PASS.
  This qualifies sampled byte locations, not packed latch behavior.
- Focused C89 VGA memory suite exit 0, 10 PASS lines, exhaustive
  2,097,152 byte-location checks plus selector-combination and refusal
  cases; evidence/v0264-host-vga-memory.log. Focused video registers
  suite exit 0, 49 PASS lines, exact high-bank owner roundtrip,
  full-capacity refusal, configuration and observation failure;
  evidence/v0264-host-video-registers.log. The base-only VDD link
  guard still passes. Shared Windows and VGA paths unchanged.
- Full make test-all exit 0, 377 PASS lines;
  evidence/v0264-host-test-all.log. 169 native jobs planned, not
  executed; evidence/v0264-native-list.log. Freestanding GCC 32-bit
  C89 syntax checks for both changed hardware implementation units
  passed with stand-in Watcom keyword/limits header. No actual
  native v0264 compile or Windows execution. No repeat runtime test.

## v0265 — ordinary layout transition fence
- Focused video-registers suite exit 0, 53 PASS lines, including
  actual-shaped IBM VGA and ET4000 layout changes, mapping revocation
  before OUT, retained dirty rows and exact capture/replay. Partial
  closure or low-alias readback failure suppresses the OUT; a later
  contradiction invalidates historical coverage.
  evidence/v0265-host-video-registers.log.
- Full make test-all exit 0, 381 PASS lines;
  evidence/v0265-host-test-all.log. The base-only relocatable link
  guard also passes with explicit strong stack protection enabled
  (evidence/v0265-stack-protector-link.log); the user reports that the
  corrected prior host build works.
- Native inventory 169 planned jobs, not executed;
  evidence/v0265-native-list.log. Freestanding GCC 32-bit C89 syntax
  checks for the changed map and VDD context passed with stand-in
  Watcom keywords (evidence/v0265-freestanding-check.txt).
  No actual Open Watcom v0265 compilation or 86Box execution here.
  No new hardware qualification and no new native test requested.

## v0266 — closed-aperture configuration requalification
- Focused video-registers suite exit 0, 57 PASS lines:
  evidence/v0266-host-video-registers.log. IBM blanked synchronous
  reset entry/release, actual VMM fence, fresh SEQ/GC mapping
  readback/restored selectors, exact VRAM/latch and pending AC/DAC
  roundtrip. Failed closure or refresh, pending/blocked direct page
  and capture refusal, dropped reset release, ET4000 unqualified
  reset and extension configuration blocked before mapping.
- Full final make test-all exit 0, 385 PASS lines;
  evidence/v0266-host-test-all.log. The strict base-only relocatable
  link check also passes with explicit strong stack protection
  (evidence/v0266-stack-protector-link.log).
- Native inventory 169 planned jobs, not executed;
  evidence/v0266-native-list.log. Freestanding 32-bit GCC C89 syntax
  checks pass all four changed implementation units, with Watcom
  keyword/limits stand-ins; evidence/v0266-freestanding-check.txt.
  No actual Watcom v0266 build or 86Box Windows runtime test here,
  no newly supplied hardware qualification, no repeat requested.

## v0267 — prospective scratch admission
- Focused video-registers suite exit 0, 62 PASS lines;
  evidence/v0267-host-video-registers.log. Qualified sequential and
  packed page grants reject last-clean pressure without committing,
  collective bank and qualified standard mapping changes pre-fence,
  actual alternate readback reprojects and post-fences, failures
  before/after OUT terminal. Missing/unknown/blocked map refuses page
  without losing prior proof; contradictory observations still lose
  proof. Exact host capture/replay from retained last clean group.
- Full make test-all exit 0, 390 PASS lines;
  evidence/v0267-host-test-all.log. Base-only relocatable link check
  also passes with explicit strong stack protection
  (evidence/v0267-stack-protector-link.log).
- Native inventory 169 planned jobs, not executed;
  evidence/v0267-native-list.log. Freestanding 32-bit GCC C89 syntax
  checks pass all four changed implementation units with Watcom
  keyword/limits stand-ins; evidence/v0267-freestanding-check.txt.
  No actual Watcom v0267 compile or 86Box runtime here; no new
  hardware qualification or native repeat. MEDIATE is not a
  completed native instruction or transparent full-capacity guest.

## v0268 — bounded V86 byte instruction completion

- Focused video register suite: 64 PASS lines; independent 2,688
  addressing/byte-reg/direction/segment combinations with each
  truncation point and excluded opcode checks; private real model
  byte MOV completion with exact IP and register updates on both
  IBM VGA and ET4K, failure without retirement. Evidence:
  evidence/v0268-host-video-registers.log.
- Full `make test-all` exit 0, 392 PASS lines:
  evidence/v0268-host-test-all.log. Chipset-neutral relocatable
  link independently passes under explicit strong stack protection:
  evidence/v0268-stack-protector-link.log.
- Freestanding 32-bit GCC C89 syntax checks of both changed C units
  with Watcom keyword/limits stand-ins:
  evidence/v0268-freestanding-check.txt. Native build inventory
  unchanged, listed not executed: evidence/v0268-native-list.log.
  No Watcom build or new 86Box runtime. Native route remains DIRECT
  only. RETIRED means normalized frame, not native hook disposition.

## v0269 — isolated native V86 retirement probe

- Full `make test-all` exit 0, 394 PASS lines, including the
  native-shaped C probe and LE pack fixtures (host only):
  evidence/v0269-host-test-all.log. The subsequently added DOS
  reporter mock and final focused suite pass separately:
  evidence/v0269-host-retirement.log. Expected negative-case
  DOS reporter outputs are part of the mock test, not host failures.
- Native probe covers assignment and PTE closure, exact byte
  write/read client register/offset and sentinels, code alias
  refusal, RF clear/TF refusal, wrong VM/event, no retry after
  failed publication, safe retention on revoke failure. LE
  profile tests independent service and callback fixture bytes,
  mutations and relocation/terminal-path audit.
- 32-bit freestanding GCC C89 syntax checks (Watcom keyword
  stand-ins), and strong stack-protection generic VDD link audit:
  evidence/v0269-freestanding-check.txt and
  evidence/v0269-stack-protector-link.log. Native inventory
  175 planned jobs, not executed: evidence/v0269-native-list.log.
  Watcom unavailable here; no actual native assembly/link or
  Windows runtime. Actual D0 reservation/client-frame ABI and
  instruction retirement are unqualified until the user runs the
  controlled PALRET test. Do not use production VDD with this probe.

## v0270 — native refusal and initialization phase correction

- Actual user v0269 native PALRET result: Enhanced recognized,
  versioned VxD reply, state=5 reason=1, zero faults/retirements;
  reservation refused, no native instruction qualification.
  evidence/v0269-native-PALRET.TXT.
- Full `make test-all` exit 0, 397 PASS lines:
  evidence/v0270-host-test-all.log. Decoder suite checks widened
  fields remain refused on LP64. Final focused rerun after adding
  poisoned preflight/readback buffers also passed:
  evidence/v0270-host-retirement.log. Checks cover invalid early
  handle/no early services, Device_Init-only gated assignment,
  all distinct refusal paths, report snapshots, unwritten
  buffers and partial assignment veto, unchanged controlled
  native-shaped instruction tests and LE packer fixtures.
- Freestanding 32-bit GCC C89 syntax/type-limit checks PASS
  (Watcom keyword stand-ins, warning-free):
  evidence/v0270-freestanding-check.txt. Strong stack-protection
  generic VDD audit PASS: evidence/v0270-stack-protector-link.log.
  Native inventory 175 planned jobs, not executed:
  evidence/v0270-native-list.log. v0270 native Watcom and
  86Box runtime still pending; same controlled test only.

## v0271 — early global claim, late VM verification

- Actual v0270 native report: matching Enhanced mode/version,
  global/system C0–DF words FFFFFF00, D0 PTE 0012B267, refusal
  before any page access, fault or retirement. User confirmed
  EMM386 disabled and exclusion configured. Original report:
  evidence/v0270-native-PALRET.TXT.
- Full `make test-all` exit 0, 397 PASS lines:
  evidence/v0271-host-test-all.log. Focused suite:
  evidence/v0271-host-retirement.log. Mock native phase tests
  verify early global-only assignment, no system services,
  missing/partial reservation and duplicate init refusal, late
  current/exact system and global/system bitmap checks,
  untouched system PTE, and mandatory guest claim at VM_Init
  and ARM. Existing exact client/fault/retirement, fallback and
  revoke tests remain passing. Reporter and pack fixtures passed.
- Freestanding 32-bit GCC C89 syntax/type-limit checks (Watcom
  stand-ins): evidence/v0271-freestanding-check.txt. Strong
  stack-protection generic VDD boundary link:
  evidence/v0271-stack-protector-link.log. Native inventory 175
  planned jobs, not executed: evidence/v0271-native-list.log.
  Actual Watcom build and native Win3.1 runtime are still
  unverified for v0271; no actual retirement qualification.

## v0272 — native early reservation confirmed, backing admission correction

- Actual v0271 Enhanced report after complete reboot: version
  0271, early global D0 bit transitions from clear to set, retained
  global/system claims, hook installation observed (0FFF), system
  D0 PTE 000D0007. Backing admission refused (reason 2), no ARM,
  guest claim verification or instruction retirement. Original:
  evidence/v0271-native-PALRET.TXT. Before cold reboot startup
  had UMB error and splash stall; user reports success after cold
  boot with existing exclusion and diagnostic.
- Full `make test-all` exit 0, 398 PASS lines:
  evidence/v0272-host-test-all.log. Focused:
  evidence/v0272-host-retirement.log. Both U/S values on owned
  PG_SYS and native frame PTEs, distinct twelve backing refusal
  cases, exact read-only diagnostics, changed PFN, unwritten PTE
  refusal, existing reservation, alias, exact client, RF, fault,
  retry and teardown proofs. DOS reporter and pack fixture PASS.
- Freestanding 32-bit GCC C89 syntax/type-limit check with Watcom
  stand-ins: evidence/v0272-freestanding-check.txt. Strong
  stack-protection generic VDD boundary audit:
  evidence/v0272-stack-protector-link.log. Native inventory 175
  planned jobs, not executed: evidence/v0272-native-list.log.
  Actual Watcom build and client-frame/fault retirement remain
  unqualified for v0272. D0 is a diagnostic-only address.

## v0273 — native v0272 retirement PASS and reusable client transaction
- Actual matching user v0272 native PALRET report:
  evidence/v0272-native-PALRET.TXT. Reservation observed 1FFF;
  private backing and client-frame PTEs both have U/S set;
  two native faults and two retirements, exact DX:AX 12365A7B,
  final state 3, reason 0. RF was not set in the native faults;
  RF clearing remains host-tested rather than natively qualified.
  This supersedes the v0272 pending native qualification above.
- Full `make test-all` exit 0, 401 PASS lines:
  evidence/v0273-host-test-all.log. Subsequent test-only changes
  preserve the legacy port-image-fault regression and check binding
  refusal; final focused video/model/chipset-boundary run exit 0:
  evidence/v0273-host-video-final.log.
  Shared retirement/probe focused suite:
  evidence/v0273-host-retirement.log.
- Freestanding 32-bit GCC syntax/type-limit checks with Watcom
  stand-ins: evidence/v0273-freestanding-check.txt.
  Strong stack-protection generic VDD boundary audit:
  evidence/v0273-stack-protector-link.log.
  Native inventory: 176 planned jobs, not executed:
  evidence/v0273-native-list.log.
- No native Watcom build or runtime of v0273 was performed here.
  The isolated v0272 native result does not qualify a production
  VDD callback or live hardware mediation. Production physical
  owner routing remains DIRECT-only; D0 is diagnostic-only.

## v0274 — staged live sequential owner byte and exact scratch witness
- Full `make test-all` exit 0, 405 PASS lines:
  evidence/v0274-host-test-all.log. Focused live-byte test:
  evidence/v0274-host-live-owner.log. Actual physical host model
  on IBM VGA and ET4000AX 1MiB, separate read/write banks, all
  write modes and both read modes, immutable backing, dirty
  every canonical group, exact witness write, disjoint direct
  grants, bank pre-fence, full capture/replay with exact latches
  and updated memory. Hidden AC/DAC phases and selector/bank/clock
  replay verified. Failed closure, mapping setup, failed unblank
  after snapshot, late read scope loss and no read publication.
- Generic chipset-free strong-stack-protection link succeeds:
  evidence/v0274-stack-protector-link.log. Freestanding 32-bit
  GCC C89 syntax check using a small string-header stand-in:
  evidence/v0274-freestanding-check.txt.
- Native build inventory 176 planned jobs, not executed:
  evidence/v0274-native-list.log. No actual Watcom build, physical
  native owner event, packed/odd-even mediation or production
  native router qualification. Hardware-focused tests use a model.
  Native PALRET PASS is still v0272; no repeated D0 test needed.

## v0275 — guarded live native owner event
- Full `make test-all` exit 0, 409 PASS lines:
  evidence/v0275-host-test-all.log. Final focused rerun after
  adding explicit captured-byte comparison and reverse owner replay
  (test-only): evidence/v0275-host-native-owner-final.log; exit 0.
  Native-shaped VMM frame/PTE fixture combined with real live
  sequential byte algorithm on independent physical model, both
  IBM VGA and ET4000AX 1MiB, independent bank directions, complete
  latched/witness state and exact frame/IP, actual frame/code PFNs.
  Pure MEDIATE forecast, wrong-generation/page/current/alias/RF/
  scope/opcode/DIRECT refusals; mutations inside VMM fence,
  during latch snapshot, after guest byte, dropped GPR/flags/IP
  stores and stale proof after actual IP store. Terminal logical
  map and bus fault, no implicit grant or retry.
- Prior native isolated qualification still v0272. Existing PALRET
  success/refusal, protocol and packer host fixtures all pass.
  No native v0275 build or runtime; production hook DIRECT-only,
  packed/odd-even live routes and actual native scope pending.
- Chipset-free strong-stack-protection relocatable link:
  evidence/v0275-stack-protector-link.log. Freestanding 32-bit
  GCC C89 syntax/type-limit check with small string/limits stand-ins:
  evidence/v0275-freestanding-check.txt. Native inventory 176 planned
  jobs, no tools invoked: evidence/v0275-native-list.log.

## v0276 — qualified routed live owner byte
- Full final `make test-all` exit 0, 414 PASS lines:
  evidence/v0276-host-test-all.log. Focused final
  evidence/v0276-host-routed-owner.log exit 0. Native-shaped
  frame and VMM plus physical model: IBM aligned chain4,
  ET4K packed chain4 (16 direction-specific bank selectors,
  both edges, all lanes, bank-zero selector pair), B800 odd/even
  for both boards. Real direct coverage ledger, exact reachable
  scratch/MEDIATE, single native byte event and IP retirement,
  immutable backing, untouched plane masks, actual model latches,
  reverse owner switch. Pure unsupported mode/missing-window
  refusals. B800 alias optional, bounds, disjointness and mapping
  failure tests. Eight exact GNU-translated native bus shim bytes,
  with no relocations. No nonzero packed latch formula inferred.
- Generic strong-stack-protection relocatable link:
  evidence/v0276-stack-protector-link.log. Freestanding 32-bit
  GCC C89 syntax checks using tiny string/limits stand-ins:
  evidence/v0276-freestanding-check.txt. Native inventory:
  176 planned jobs, not executed, evidence/v0276-native-list.log.
- Actual isolated v0272 PALRET PASS remains the only native
  retirement qualification. No Watcom build, new native runtime,
  real selected-VDD B800 mapping, production hook mediation, or
  native PM/scheduler/debug scope qualification at v0276.
  Production hook DIRECT-only; no repeat D0 test requested.

## v0277 — integrated startup and guarded native page dispatch
- Focused integration run: evidence/v0277-host-runtime.log (83 PASS lines).
  Actual control-to-system bootstrap and page-hook dispatch on IBM VGA and
  ET4000AX host models; native-shaped client frame, direct mapping, physical
  mediation, private read/write, scope and RF refusal, attempted completion
  quarantine, early global claim followed by actual late system proof.
- Generic strong-stack-protection relocatable link:
  evidence/v0277-stack-protector-link.log. Freestanding 32-bit GCC C89 checks
  on six changed/new native C units: evidence/v0277-freestanding-check.txt.
  Native inventory 178 planned jobs, not executed:
  evidence/v0277-native-list.log.
- No Watcom build or actual selected-VDD runtime. Isolated v0272 PALRET
  retirement evidence stands; no repeat D000 diagnostic requested. Native
  selected board/scheduler/PM/debug scope, public services and lifecycle,
  terminal disposition and audited LE link are still required.
- Complete final `make test-all` exit 0, 418 PASS lines:
  evidence/v0277-host-test-all.log.

## v0278 — VM lifecycle, ring-0 services and resident link graph
- Final full `make test-all` exit 0, 428 PASS lines:
  evidence/v0278-host-test-all.log. Focused 89 PASS lines:
  evidence/v0278-host-session-services.log. Both hardware models run
  the selected control startup, guest BIOS/seed/image readiness, actual
  private I/O callback, suspension/resumption/stop/destroy, recycled
  generation, missing BIOS and explicit no-text-source system-only
  cases. Public service output/flags, policy/provider gates, exact
  deferred focus cancellation and query denial tested.
- Native interface audit (host): evidence/v0278-native-interface-audit.log.
  13 exact service thunk byte/ordinal paths, real native PG_SYS size/
  address/free-handle checks and byte memory primitives. GNU 32-bit
  freestanding C plus assembly relocatable graph: base VGA and ET4K,
  exactly six deliberate unresolved symbols (three selected contexts,
  0Dh service, PM and V86 API); no other unresolved symbols, no stubs.
- Strong-stack-protection generic link: evidence/v0278-stack-protector-link.log.
  Native build inventory 183 jobs listed, not executed:
  evidence/v0278-native-list.log.
- Actual selected VDD scope, native providers (BIOS, scheduler, clock,
  PM, message mode, grabber, shutdown), final API/ordinal contract and
  Watcom LE link still pending. No native build or runtime claim.
  Isolated PALRET v0272 PASS unchanged; no new D000 diagnostic.
