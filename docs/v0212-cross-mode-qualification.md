# v0212 — captured text/graphics transition qualification

## Native evidence received for v0211

Both original user reports are preserved in handoff/evidence.
IBM VGA 256 KiB and ET4000AX 1024 KiB both passed 4/4 context
switches and idle release, restored mode 03 active page zero,
and exited zero. ET4K banks alternated 32/23, clock bits 01/21,
scratch addresses 131072/262143 and KEY calls=10. The same-mode
composite transaction is native-qualified for those reference VM
configurations. This is not yet Windows VM ownership.

## New narrow cross-mode admission

PALVCTX CROSS creates two actual BIOS-established images on the
same known board: mode 03 text and mode 13 chain-4 graphics.
The independent reference mapping, synthetic verified backing,
full plane/latch oracle and guest continuation from v0211 are
reused, with independent full base register checks after each
grant. The BIOS is called to establish each image before the
manager is initialized, then only for final text restoration.
The physical register images are replayed directly, not by
mode-set calls. Do NOT query BIOS current-mode variables during
switches; BIOS bookkeeping is not virtualized by this diagnostic.

Prior v0207 native evidence already inventories CR32-37, SR06-07
and AC16 for modes 03/12/13 and ET4K 2E/2F on the reference
256/512/1024 KiB configurations. Within each card capacity all
inventoried fields matched. 1MiB: 28,00,08,00,43,0F; 256/512
KiB: 28,00,08,00,43,0E; SR06-07=00,FC and AC16=00.
A repeat inventory-only run is unnecessary. The new test verifies
fresh capture inventories of 03/13 and refuses incompatible
configuration before the first switch. Before EVERY cross-mode
ET restore, a read-only inventory check compares current hardware
with the target while blank, with KEY established by outgoing
capture; a mismatch returns restore failure BEFORE any base timing
write. The existing post-reset guard/reacquire remains in place.
3CD is intentionally excluded from configuration equality; the
target bank is independently restored and checked.

Matching the limited known register inventory is necessary,
not a general guarantee of cross-mode safety. The experiment
admits only the two explicitly named BIOS-established standard
modes on the confirmed disposable reference VM. No arbitrary
SVGA clock or timing reconstruction, undocumented register
writes, VESA, or chipset-specific production workaround is added.
Do not use this as a production transition whitelist.

## Native testing

Build from repository root:

    sh dos/build-vctx.sh

Copy the freshly built build/dos/PALVCTX.EXE into disposable
standalone DOS 86Box (not a Windows DOS session), starting in mode
03 with 80x25 text, active page zero. Entire VRAM is overwritten,
including font planes; ordinary active text and cursor are restored
at exit. Run on IBM VGA, then ET4000AX:

    PALVCTX CROSS 256
    PALVCTX CROSS ET4K 1024

Use actual configured ET4K capacity (256 or 512 also accepted).
Each run writes PALVCTX.TXT, save separately. Expected marker
v0212, two verified mode 03 and two verified mode 13 images,
4/4 context switches, release PASS, cross-mode replay PASS,
text restored and exit zero. ET4K should show initial inventory
match, then bank 32/23 at 1MiB. The screen may remain dark during
test, and full memory verification takes time. A mismatch is a
meaningful refusal, not an invitation to bypass the guard. Save
the report even if failure. No repeating previous same-mode
tests or Windows tests.

Host tests cover IBM in both DAC commit models, ET4K 256/512/1024,
timing write loss, wrong layout, Windows refusal, mismatched
initial extension inventories, mismatch before a restore, and
configuration changes after reset. No changes to shared C89
context engine, renderer or production driver.

Next: exact guest memory-write effect resolution and virtual
access layer (including address mapping, latch evolution, per-plane
masking and unknown-effect invalidation); public VMM interface
integration and PALPROBE loader qualification. Defer arbitrary
SVGA transition/config writes until specifically justified.

Full host test-all exit 0, 258 PASS lines. ASan/UBSan on IBM
CROSS and buffered ET4K 1MiB CROSS passed, and native-path C89
syntax and shell syntax checks passed. Native hardware execution
of the new test remains pending.
