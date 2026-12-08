# v0200 — original Win31 display resources, native trial

## Evidence

The maintainer returned PALRES2.TXT (v0199 structural audit): all 80
identities/flags/sizes matched the previous inventory, no decode errors
or unresolved child references. The 96 DPI profile records structural
geometry, resource memory flags, group linkage, hotspot coordinates
and stock font descriptors only. No donor pixels, palette values,
proprietary strings, executable code or actual font files are present.

The first donor-free candidate includes 78 resources:
34 bitmaps, 11 cursor images and directories, 13 icon images and five
directories, three OEMBIN entries and new version metadata. Two custom
STRINGS resources (1000/1010) are intentionally omitted. Their role was
not documented, and the Palettium source does not reference them. This
is an explicit native compatibility hypothesis, not proof of omission
safety. Do not synthesize opaque payloads merely to reach 80 entries.

## New generation path

The Python standard-library generator reads the checked-in
profile-96dpi.json, draws original integer pixel shapes, packs bottom-up
DWORD-aligned DIB rows (12- or 40-byte header, as indicated by the
profile), and serializes group directories and cursor hotspots. Icon
and cursor source images have independent XOR and AND masks. The eight
color icon variants use indices 0–7 despite the 16-entry DIB palette;
other variants are monochrome and 16 color. All 34 OBM IDs are present;
group IDs, child linkage, flags and image lengths match the structural
profile. The 56x39 checkbox strip contains independent 14x13 cells;
legacy masks and control strip state ordering are candidate semantics
requiring real USER testing. Our original colors are standard RGB
roles, not copied resource palette bytes.

OEMBIN/1 has nine metric WORDs (17,17,2,2,1,1,0,1,1) and 21 independently
chosen RGB system color quads. OEMBIN/2 contains 48 original RGB
swatches. OEMBIN/FONTS encodes three compact LOGFONT records (76 bytes,
Terminal/Courier/Helv) using the observed functional font descriptor
fields, not physical glyphs. The driver continues using system fonts
already supplied by the installed Windows OS. Version metadata uses
Win16 ANSI block format (no Win32 wType/Unicode fields), with Palettium
identity and appropriate target filename.

No third-party graphics or font assets. One chipset-neutral profile,
one generator; only version metadata differs between ET4000 and S3.
Direct Microsoft-format Win16 RES encoding, identical envelope to the
old extraction utility, avoids a second resource compiler format path.
WRC still binds the generated RES to the native NE binary.

Public ABI references:
- Windows 3.1 Programmer's Reference, Volume 4, chapters 1 and 7:
  https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Windows_3.1_Programmers_Reference_Volume_4_Resources_1992.pdf
- Historical discussion of checkbox and button corner roles (not artwork):
  https://libwinui.com/background/themes/winold/
- Prior v0199 resource contract.

## Build

From repository root, with Open Watcom configured:

    sh tools/build-palwin31-complete.sh --original ET4K

Or for S3:

    sh tools/build-palwin31-complete.sh --original S3T64

No VGA.DRV path or access needed in this mode. The generator creates
tests/exes/PALBOOT.res, binds via WRC, verifies all 78 bound resource
identities, flags and generated payload bytes (only zero alignment
padding allowed), and retains all native import/segment audits.
The legacy command with a donor pathname still works as a temporary
control. Outputs retain standard 8.3 target names.

Trace includes PALETTIUM BUILD v0200 [chipset] ORIGINAL RES, or
DONOR/UNBOUND RES for the old configuration. Only the diagnostic
version marker changed in native C; no renderer, VDD, grabber or
hardware action changes. No requirement for .RC or generated art to
be checked into version control; the deterministic source generator
is the original artwork source and RES output is generated at build.

## First native trial

Prefer the known working ET4000 Enhanced installation, snapshot VM
and retain the previous resource-bound driver and SYSTEM.INI. Use the
same known-good display mode, VDD/grabber and config as before. If the
current VM is S3, it is also a valid first resource test in its prior
software-only configuration (S3Accel=0). Do not enable S3 Enhanced
acceleration or perform OEM debugging. Copy the newly built DRV into
the VM (confirm); remove old PALLOG.TXT before startup.

1. Boot Enhanced. Observe startup and desktop; use a clean icon cache
   for the test if Program Manager retains cached assets.
2. Menus, scrollbars (both arrow directions and disabled state),
   minimize/maximize/restore and system menu, check/radio states
   (Paint Image Attributes), warning/info/error icons, cursor changes.
3. Control Panel Color dialog/basic swatches and fonts; check
   Notepad, Write, File Manager, Paint text.
4. If all working, one ordinary DOS prompt Alt+Enter/EXIT round trip
   and clean Windows shutdown. No routine Standard repeat.
5. Send PALLOG.TXT, report visible problems and screenshot if needed.
   If compilation/binding fails, return compiler or audit error.
   If desktop fails, recover log if present and restore the saved
   driver/configuration. Do not try random SYSTEM.INI changes.

The splash displayed by WIN.COM may be separate from NE resources;
this milestone does not replace LGO/RLE components. This is not a
native-validated resource release merely because host tests pass.
