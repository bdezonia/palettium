# v0150 — driver naming and diagnostics

After v0149's large-code-model native test, the user reported
"testing looks good". Exact v0149 map sizes and boot log were not
supplied. This naming-only release changes no rendering, hardware,
activation gates, DDI ordinals, residency policy or memory model.

## Canonical driver basename

P + hardware ID (one through five uppercase ASCII letters/digits) +
two-character OS ID. The basename is at most eight characters,
and the extension is selected for the actual driver component.

| Hardware ID | Windows 3.1 | WfW 3.11 | Windows 95 | Windows 98 |
| --- | --- | --- | --- | --- |
| ET4K (ET4000AX) | PET4K31 | PET4K3W | PET4K95 | PET4K98 |
| S3T64 (Trio64) | PS3T6431 | PS3T643W | PS3T6495 | PS3T6498 |

Future hardware IDs identify the actual backend, and may distinguish
variants if they need distinct binaries. A validated common Windows
3.1/WfW binary may retain the 31 name. Only PET4K31 is an existing
combined display-driver build; the other names reserve conventions,
not advertised support. The older PALSTAGE/PALTRIAL/PALX386/PALXHOOK/
PALXRPT development experiments keep their diagnostic names.

tools/driver-name.sh validates and generates the canonical basename.
The native build and complete resource binding call the same helper.
The build uses explicit hook/repaint flags instead of branching on
the driver filename. The internal NE module name remains DISPLAY.
Host output map, generated linker recipe and export-list names use
the same target stem. Historical docs and evidence keep original names.

## Host validation

Clean host regression suite: 185 PASS messages, including all eight
valid name combinations, invalid identifiers, build/resource identity,
log create/append and nested repaint suppression. Actual native build
and renamed-driver runtime are pending.

## Build and install

From the repository root, using your existing Watcom configuration:

    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv

The command now generates tests/exes/PET4K31.DRV, with the same
startup resource binding and link/import/segment/residency audits.
The existing build script names stay unchanged. PALBOOT.res is the
local donor splash/resource bundle, not the diagnostic log.

In DOS, preserve the v0149 PALWIN31.DRV fallback and SYSTEM.INI
backup. Copy the NEW PET4K31.DRV to C:\WINDOWS\SYSTEM. Change only
the driver entry in the existing [boot] section:

    display.drv=PET4K31.DRV

Keep the OEM VDD/grabber and appropriate Palettium mode/permit keys
from the working configuration; do not change those for this test.
Do not attempt to switch the live driver. On restart, verify the
v0150 marker and basic Enhanced drawing, text, cursor and shutdown.
If needed, restore display.drv=PALWIN31.DRV from DOS and the snapshot.

## Diagnostic filename

All driver variants now write C:\PALLOG.TXT, including startup,
rendering and shutdown diagnostics (not just boot). The create/append
semantics and KERNEL-only APIs are unchanged. Save the new log before
the next launch. The old PALBOOT.TXT can remain as historical
evidence but will not receive v0150 events. The new build marker is
PALETTIUM BUILD v0150. Send PALLOG.TXT and PET4K31.map for the smoke
test and actual large-model segment capacity record.
