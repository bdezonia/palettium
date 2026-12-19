# v0289 — physical VGA aperture admission

## Recalibrated native evidence

Actual fresh v0288 status: `75:00`, green 15h, red 02h.
User recovered a previously corrupted SYSTEM.INI. BOOTLOG(5).TXT is
779 bytes, loads VGA.DRV, GDI.EXE, and DISPLAY.drv and ends at
LoadSuccess = DISPLAY.drv after INIT=Display. It does not establish
INITDONE=Display, a usable desktop, or a good DOS handback.
The old PAL*.TXT probe files are not expected from PALVDBG.386.
No inference from stale earlier logs or changed setup is needed.

75:00 means current owner and page classification succeeded, but
the owner-map returned UNPROVEN. The direct VMM mapping was
not attempted. The prior trace did not retain the requested page
or specific VGA configuration, so the exact reason is not known.

## Distinguish an inactive aperture from an unknown one

The standard VGA Graphics Controller Miscellaneous register
bits 3:2 select a 128K aperture or a 64K/32K/32K subwindow.
Documentation: FreeVGA, Graphics Registers, Memory Map Select:
https://courses.cs.vt.edu/~cs3204/fall2007/pintos-stanford-anon/specs/freevga/vga/graphreg.htm

The page dispatcher and ownership fence cover all 32 reserved
4KiB pages A0000-BFFFF, while the previous qualified owner-map
decoder required the particular page to be inside the active window.
For instance, B8000 during qualified A000 graphics, or A0000 during
qualified B800 text, incorrectly became the same UNPROVEN as an
unknown hardware layout. Windows can have legitimate access outside
the currently active subwindow; a physical owner mapping does not
require software emulation of that address's byte semantics.

Add an explicit EMPTY footprint to the board range contract.
The shared helper qualifies the existing layout on a representative
active block before accepting an outside-window page. Only existing
qualified standard A000 64K / B800 32K layouts are extended. The
adapter still establishes exact profile, valid extension state and
bank restrictions; 128K, B000-only, nonqualified pipelines/banks and
mismatched mapping fields are not newly certified. Nonzero packed
ET4K banking remains unchanged. No assumption that generic SVGA
boards share the same mapping.

EMPTY does not dirty any row, but adds the page to the same active
exposure mask; future prospective register changes project it again.
An unsupported intermediate configuration closes all such mappings
before OUT, not merely pages previously touching VRAM. The ordinary
scratch witness, private backing, ownership, exact PTE audit, failure
and quarantine gates are unchanged. An empty write footprint is not
a claim that a read returns any particular value or updates latches
in any particular fashion. The exact guest and live-byte decoders do
not acquire new capabilities.

This is a legitimate shared correction, not proof that native 75:00
was necessarily an inactive-window request. The recovered BOOTLOG
does not distinguish that case from other still-unsupported layouts.

## If a native layout refusal remains

Keep all v0288 diagnostic codes. On UNPROVEN with a valid observed
standard register shadow, the frozen ISABugger now records:

* left hex E0..FF: exact requested page = A0h + (left - E0h).
* right hex dd: bits 2:0 = (SEQ[4] & 0Eh) >> 1;
  bit 3 = GC[5] bit 4; bits 7:4 = GC[6] low nibble.
* green LED byte: bits 1:0 = SEQ[0] low bits, bit 2 = Misc bit 1,
  bits 4:3 = GC[5] write mode, bit 5 = GC[1] low nibble nonzero,
  bit 6 = GC[3] low five bits nonzero, bit 7 = GC[8] != FFh.
* red = unchanged existing terminal freeze reason.

Example F8:53 (green 07) = B8 page with sequential A000 layout
(SEQ4=06h within the relevant bits, GC6=05h), ordinary active memory.
The diagnostic describes the shadow, not a new hardware readback.
An unavailable valid shadow retains 75:00. Other failures retain
existing codes. Explicit lab-only debug I/O, no extra VMM/VRAM or
hardware-register read. No alternate file name or new DOS probe.

## Validation

Two new selected-board regressions exercise graphics -> inactive
B800 exposure without dirtying VRAM -> active graphics -> fenced
text transition -> inactive A000 exposure -> active B800 -> unknown
layout refusal with exact frozen-data encoding. Existing exact
routed, packed, scratch exhaustion, unknown pipeline, partial fence,
image and lifecycle regressions remain active.

Host video-registers suite: 119 PASS lines, including the chipset
boundary audit. Native ABI/link-graph suite: 14 PASS lines and all
three LE packer tests. GNU 32-bit selected lab graphs resolve;
strict unsupported service remains explicit. Open Watcom native
build and actual 86Box execution not available in this workspace.

## Repeat the existing native setup

Build and pack with the same commands and replace PALVDBG.386.
Do not edit or rename any SYSTEM.INI entries, display/grabber files,
or probe files. Use the now repaired configuration with stock VGA.
Cold boot; move old BOOTLOG aside, WIN /3 /B. Report status screenshot
and fresh BOOTLOG if produced. If desktop appears, normal exit only;
no DOS apps/grab hotkey yet.
