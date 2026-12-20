# v0303 system-owner reset qualification

The [v0302 native DOS report](../handoff/evidence/v0302-RESET-native.TXT)
covers the 1 MiB ET4000AX in 86Box. The sequence asserts SR00=01,
programs SR01–04, Misc, CR34, CR31 and SR06/07, then releases with
SR00=03. All four passes completed. Each memory pass checked A000
reads before rekeying and all VRAM after rekeying. Separate passes
checked a four-plane latch witness across release and rekeying.

| Entry BIOS mode | Bank before/after | Misc before/after | Latches before/after | CR3F before/after/repeat |
| --- | --- | --- | --- | --- |
| 03h | 00/00 | 67/E3 | B8 E1 0A B3 | 00/00/PASS |
| 12h | 11/11 | E3/E3 | 51 08 E3 5A | 00/00/PASS |

Both passes for each mode also reported AC phase PASS, DAC continuation
11,22,33 and a matched extension inventory. The DOS program returned
exit code 0 after restoring mode 03 page 0. The report measures the DOS
sequence on this emulator. The Windows desktop and normal Windows exit
still require a native Enhanced-mode run.

## Owner-map changes

The common VGA observer supports an optional board-supplied ordered
reset profile. Windows closes physical aperture mappings before the
opening write. The board checks its live controls with the aperture
closed. The observer keeps page grants and capture suspended until
the complete ordered setup passes readback. Ordinary owner I/O is
issued once. Internal I/O uses only ordinary indexed selector writes
and register reads. The driver preserves the guest's selectors and
performs no KEY sequence, aperture transfer, AC read or DAC access
to qualify the reset.

The AX profile uses the observed KEY enable, unblanked sequencer,
known AC data phase at index zero with PAS clear, bank/Misc pair,
and inventoried controls. It checks the physical bank, CR31–37,
CR3F, SR00–01 and SR06–07 before assertion and again at release.
It requires the measured data write order and values, including the
unblanked SR01. It permits reselection and ordinary readback of the
expected CRTC control plus the observed Misc read. Release also
compares the full standard SEQ and GC pipeline with the shadow.
An incomplete sequence remains fenced. A contradictory sequence or
failed release verification cannot republish the map.

Only a verified release qualifies the subsequent active-color CR3F=00
repeat. Because Windows programs other CRTC controls between release
and this OUT, the driver also checks the live prior immediately before
the original OUT, then checks readback and bank afterward. This works
for separate index/data or an atomic indexed word. A pre-existing
nonzero CR3F cannot be hidden by the guest's zero write. Remapping
still goes through ordinary page admission and dirty-row accounting.

The shared code contains no Tseng register table. The IBM VGA binding
keeps its existing blanked-reset contract. The AX profile does not
qualify other reset forms, adapters, or DOS VM switching.

## Host checks and next native evidence

The owner callback regression exercises both bank/Misc pairs, actual
indexed control reads, atomic and scalar writes, verified closure,
release and demand remapping. It injects an entry CR3F mismatch, a
dropped selector, incompatible AC state, early release, a clock
readback mismatch, a changed release-time pipeline or CR3F, a changed
CR3F request and a late CR3F mismatch masked by the physical write.

The COM2 dump identifies this build with V 0303. A Q line near the
header preserves the first reset attempt even when the ring wraps.
Its hex fields are entry Misc, SR01, known access flags, AC index with
bit 7 for data phase, final configuration and matched data-write count.
A successful measured release gives final fields 00 0B. Configuration
03 means blocked and 04 means the sequence was still in progress.
G and X retain the first block and loss as before.

Use [the v0303 procedure](../handoff/HANDOFF-v0303.md). The latest
actual Windows evidence remains the v0300 abort during display startup.

Validation for this overlay passed the complete host test-all target,
the focused video-register regression, the strict and lab GNU 32-bit
link checks and the four synthetic packer tests. The Open Watcom
build, installation and native Windows run are pending.
