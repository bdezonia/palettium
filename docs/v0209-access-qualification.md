# v0209 — native hidden-phase continuation qualifier

This is a separate diagnostic mode in PALVCTX, not a driver change.
v0206 IBM VGA and v0207 ET4000AX plane/latch results remain accepted.
v0208 added the shared tracked AC/DAC access state and strict ET4K
extension inventory/bank restore boundary; both were host-tested only.
This milestone tests those actual hardware-side functions using
independent expected transaction results rather than just comparing
saved and restored software fields.

## Running the qualification

Use the normal Open Watcom v2 DOS build from the repository root:

```sh
sh dos/build-vctx.sh
```

Copy build/dos/PALVCTX.EXE into a disposable 86Box VM snapshot.
Outside Windows, at the ordinary DOS 80x25 color-text page 0 prompt:

```bat
PALVCTX ACCESS 256
```

for IBM VGA with 256 KiB, and

```bat
PALVCTX ACCESS ET4K 512
```

for the reference ET4000AX with 512 KiB. Substitute the actual
configured ET4K capacity (256, 512, 1024 KiB); use only one ET4K
capacity for this test. Do not use ET4000/W32, S3 or another chipset.
Explicit board/capacity strings are assertions, not autodetection.

These are *new* tests; do not rerun the original full-plane tests.
Both command paths write a freshly overwritten PALVCTX.TXT. Save
the IBM and ET4K reports separately. Expected build v0209, 24/24
access cases, text restored and exit 0. If the build or run fails,
send compiler/linker output or the complete report; don't try to
repair mode/extension state by forcing unsupported register values.

As with v0206/v0207, use clean real DOS (not a Windows DOS session),
no TSR or concurrent video I/O, take a disposable snapshot. The
program sets BIOS mode 12h and deliberately changes physical video
state. The screen stays blank during tests. It returns to BIOS mode
03h and checks the saved active text page/cursor, but destroys
offscreen memory, other pages/fonts and the original graphics mode.
Do not interrupt the test; if the VM hangs, revert the snapshot.
This is not a production emulator or driver.

## 24 independent continuation cases

Cross product: DAC read/write direction (2), number of components
already consumed/written in the current RGB triplet (0/1/2), AC
next write address/data (2), AC PAS bit (0/1). Uses non-palette
AC register 13h (horizontal panning) with known value 2 and
overscan register 11h with known value 4. PAS=1 is appropriate for
these non-internal-palette indices. Captures known palette entries
255 and 0, whose RGB values are independent known constants.

Each case:
1. Establish mode-12 same-board baseline while blanked, program
   known AC values and palette entries, capture/verify and normalize.
   ET4K enables KEY and inventories extensions, using an unequal
   bank pair for 512 KiB (10h) or 1024 KiB (32h), 00h for 256 KiB.
2. Start guest 3C0 index/PAS and desired phase, begin palette access
   at index 255 and consume/write the specified prefix. Observe
   completed byte transactions in order with the shared access shadow.
3. Capture the tracked register context, retaining the guest shadow
   unchanged while ordinary register capture normalizes phases.
4. Clobber AC 11h/13h, DAC entries 255/0, selector phases and ET4K
   bank with deliberately different state. Restore the saved register
   image, with display held blank. For ET4K explicitly reenable KEY
   after the synchronous-reset sequence, obtain current inventory
   and call guarded bank replay. Reject any incompatible config; do
   not write timing or board configuration registers.
5. Replay hidden AC/DAC state LAST. Immediately continue the guest
   DAC reads/writes through entry 255 and all of entry 0, with no
   intervening address reinitialization or status read. Continue
   the AC transaction (write data, or select and write a distinct
   index), no reinterpretation based on actual observed hidden phase.
6. Compare the entire resulting DAC and all 21 base AC registers,
   including selector/PAS, to the pre-prefix baseline plus the known
   guest operations. In read cases verify every expected remaining
   and wrap-around component directly. In write cases verify both
   full final colors including the pending prefix; the test is
   valid for both immediate-component and complete-RGB commit DACs.
   Thus a saved-image equality alone is not enough to pass.

No full memory transfer in ACCESS mode, and no use of Win3.x, VDD
or grabber services. It verifies actual partial-transaction continuation,
not absent I/O trapping, IRQ/BIOS state, real video ownership, guest
aperture shadow or arbitrary extension replay.

## Evidence and failure handling

Log flushes each case header, stops on the first failure and writes
the exact stage, first palette/attribute mismatch if available,
and saved/current extension inventory for first ET4K case/failure.
Text recovery follows the same outer procedure as the previous
diagnostic. Failure may occur after register/palette modification;
it does not claim transparent restoration on failure. Exit 2 is
argument/DOS/log preflight refusal; exit 1 failed test/recovery.

The original PALVCTX 256 and PALVCTX ET4K ... commands remain
available, with the version changed to v0209. Their implementation
is unchanged apart from command routing/build inclusion.

Host workflow doubles include independently modeled immediate and
buffered-complete-RGB DACs, key loss on synchronous reset, continuation
faults corrupting DAC values / AC phase, rejected extension bank
and changed configuration, plus existing plane/restore faults.
These are not native hardware timing or Watcom ABI evidence.

Next: native qualification followed by composite ownership and
authoritative scratch tracking. Need a complete trap policy before
claiming arbitrary VM save/restore, and v0202 PALPROBE native loader
check remains pending. No VESA, no S3 OEM acceleration work.
