# v0304 — owner attribute writes in stock VGA startup

The [v0303 screenshot](../handoff/evidence/v0303-021841-status.webp)
shows D5:C0, green 16h, red 42h. The retained loss is an unrecognized
extension OUT to port 03C0h with AC selector 16h. The screenshot does
not encode the value written or the reset qualification record. Red
42h reports entry restore/release after a page refusal during startup.
The [BOOTLOG](../handoff/evidence/v0303-082036-BOOTLOG.TXT) is byte
identical to v0300 and ends after LoadSuccess = DISPLAY.drv without
INITDONE=Display. No new host serial bytes were reported. The cause
of the missing capture and normal Windows-to-DOS return remain open.

After CR3F in the [older v0300 trace](../handoff/evidence/v0300-071001-serial.log),
the stock driver reset the AC flip-flop with status reads, selected 16h,
wrote zero, and repeated this sequence at 17h. It then wrote 01h to
03BFh, read Misc at 03CCh and wrote 29h to 03D8h. Those are actual v0300
bytes. The later loss in the v0303 run is consistent with getting past
CR3F. No Q record was received to verify that release independently.

## Qualification

AC16 is the KEY-protected miscellaneous attribute register described
on printed page 158 of the [ET4000 data book](https://www.bitsavers.org/components/tsengLabs/Tseng_Labs_ET4000_Graphics_Controller_1990.pdf).
The v0302 probe measured AC16 at zero and reversibly changed its palette
bypass bit. The AX inventory has no saved AC17, and the v0302 DOS
probe did not write it. v0304 therefore supplies the test and VDD
together for a conditional native run on the selected 86Box profile.

The DOS RESET command now performs the two zero repeats on the live
post-release configuration in all four existing passes. It checks
the selected address with PAS clear and the live data before writing
zero, then verifies readback, bank and the next address phase. Each
report line gives prior, after and next; 100h means a check was
skipped. The following zero is a safe phase witness: it selects index
zero in address phase, or repeats the same zero if unexpectedly in data
phase. The suite checks all 21 standard attributes and all 768 DAC
components against the entry palette with the deliberate test color
accounted for. It programs the stock GC layout and issues the observed KEY sequence in
the same order as Windows. Before issuing any recovery KEY, it checks
the physical bank, selected extended controls, standard SEQ and GC
pipeline, extension access through the AC16 challenge, and A000 reads.
The earlier [v0221 native KEY results](../handoff/evidence/v0221-ET4K-QUAL.TXT)
covered a mode-control-only operation and a differently ordered disable
sequence. Both left AC16 writable on the emulator. The new probe tests
the exact Windows order. The existing partial DAC continuation,
extension inventory, independent full-VRAM and latch checks still run.
A BIOS text restore ends the DOS test.

## VDD behavior

Only the AX backend opts in to zero repeats for PAS-clear AC16 and
AC17 after an approved reset, with the measured SEQ values, Misc E3h,
bank 00h or 11h, and zero AC16 inventory. A live, zero AC17 prior is
required for every accepted repeat. There is no AC17 context guessing
or replay. Other writes retain their existing handling.

The common VGA map resolves a data-phase AC index from known IOAS,
index and flip-flop state. Before forwarding a qualified write it fences
exposed pages and checks live Misc, the selected address/PAS at 03C0h
and the selected data at 03C1h. The original OUT is forwarded once.
The observer checks selector, data and bank afterward, then the normal
access observer advances the guest phase once. The driver neither reads
input status nor writes an AC selector during verification. A missing
precheck, contradictory prior or readback, or unqualified request
leaves page admission closed. New page grants still use the normal
admission checks. The Windows layer contains no new board policy.

Only the system-only AX composition opts into the later KEY sequence.
It requires both attribute repeats, a known setup epoch and the traced
GC layout. The prefix closes the pages; the original Misc read and
matching suffix are mandatory. The observer verifies the bank, CRTC,
SEQ and GC controls while closed, then permits demand remapping in the
qualified standard planar layout. It records the disable request
explicitly. While that state is active, changed bank or unsupported
extension I/O invalidates the epoch and a latch snapshot requiring KEY
is refused. A verified owner KEY enable can leave the restricted
state while the epoch is still valid. Normal system teardown restores the
immutable DOS entry image using its existing blanked KEY procedure.
General guest ownership remains outside this qualification.

In v0304 an AC OUT loss uses a 40h-plus-reason stage, with the full
tracked selector on the right hex display and the requested byte in the
green bank. The red bank keeps the existing terminal and handback codes.
Other losses keep their prior format. If present, a serial dump begins
with V 0304.

Host evidence includes both zero repeats, exact original write counts,
page closure and remap, undisturbed AC phase, nonzero prior masked by a
write, contradictory readback, wrong selector, PAS set, missing phase
or IOAS, changed request and missing reset qualification. The KEY
tests cover the system-only boundary, interrupted or changed suffix,
a missing intervening read, mismatched pipeline, bank change refusal,
page remapping and explicit re-enable. The DOS model
also injects a nonzero AC17 prior, high VRAM damage and DAC corruption.
The [host-model report](../handoff/evidence/v0304-RESET-host-model.txt)
illustrates the expected format. Open Watcom compilation and native
qualification of the combined sequence are pending.
