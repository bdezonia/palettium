# v0199 — Win31 resource inventory and structural audit

## Observed contract (not a proven minimal set)

The maintainer supplied a metadata-only report from his VGA.DRV. It
matches the v0050 count of 80 entries and aligned FONTS size of 80 bytes.
No donor file or payload is in v0199.

| NE type | IDs | Count | Consumer / plan |
|---|---|---:|---|
| 1 CURSOR | 1–11 | 11 | USER via group; generate distinct original masks and hotspots |
| 2 BITMAP | 32734–32767 inclusive | 34 | USER controls, menus, legacy OBM calls; generate original assets |
| 3 ICON | 12–24 | 13 | USER via group; generate original images in needed color depths |
| 12 GROUP_CURSOR | 32512–32516, 32640–32645 | 11 | USER cursor lookup; build group links |
| 14 GROUP_ICON | 32512–32516 | 5 | USER system icon lookup; build group links |
| 16 VERSION | 1 | 1 | Replace VGA identity with Palettium |
| OEMBIN | 1, 2, FONTS | 3 | USER configuration, Control Panel colors, GDI stock fonts |
| STRINGS | 1000, 1010 | 2 | Unknown consumer; named custom type, not ordinary RT_STRING (6) |

The 34 OBM bitmaps include the 3-D control assets, disabled/inactive
arrows, legacy arrows/title buttons, checkbox strip, sizing/menu assets,
and associated masks. Numeric IDs remain ABI values, not artwork.
The 13 icon children suggest multiple variants for system icon groups;
the exact group mapping and images' geometries are not in the supplied
metadata. Child IDs are linkage details, not necessarily public IDs that
a new RC build must preserve. The group names are public resource IDs.

Observed masked flags (the old parser preserves bits 0x1070):
0x0040 (4), 0x0030 (12), 0x0070 (28), 0x1050 (30),
0x1030 (3), 0x1010 (3). The 0x10, 0x20, 0x40, 0x1000 bits mean
moveable, pure, preload, discardable respectively. Preserve fixed
preload arrow/wait behavior until native testing. Sizes are NE-aligned
allocation lengths, not necessarily logical byte lengths. Need not
match a donor byte-for-byte; do match public ABI and native-test
startup and UI. Custom STRINGS are separate, not assumed required
or disposable merely from their name.

## Resource formats

* BITMAP payload starts with a DIB header, not a BMP file header.
  For an uncompressed DIB, calculate DWORD-aligned row stride and
  palette size; core and info headers have different palette entries.
* ICON payload has a DIB header, palette, XOR and AND masks.
  In the combined DIB, stored height is twice image height.
* CURSOR payload adds two little-endian hot-spot WORDs before the DIB.
* GROUP_CURSOR/ICON: 6-byte directory header, then 14-byte child
  records. Cursor directory uses WORD width/height; icon directory
  uses byte width/height/color count/reserved. Both carry planes,
  depth, byte length, and child resource ID. Inspect directory
  geometry separately from DIB height before locking down convention.
* OEMBIN/FONTS is three packed Win16 LOGFONT field prefixes (five
  signed WORDs + eight BYTEs) each followed by a variable-length
  NUL-terminated face name, in OEM-fixed, ANSI-fixed, ANSI-variable
  order. These are requests for installed system fonts, not glyph
  data. Preserve native font selection and do not distribute .FONs.
* OEMBIN/1 starts with nine WORDs of configuration, followed by
  default system colors. 3.0 documentation lists 19 RGB quads and
  3.1 extends the table. Audit emits candidate tail lengths for
  19/20/21 colors, not a claim that padded length proves the count.
* OEMBIN/2 begins with a WORD count followed by RGB color entries.
  Audit reports expected logical size assuming four-byte COLORREFs.
  Confirm layout before generator; choose an original color table.

Public documentation:
- Microsoft Windows 3.1 SDK Programmer's Reference vol. 4, chapter 7,
  resource formats (https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Windows_3.1_Programmers_Reference_Volume_4_Resources_1992.pdf)
- KB Q10837 (https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/10837)
- KB Q67709 (https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/67709)
- Peter Norton, Writing Windows Device Drivers (1992), pp. 73–75
  (https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf)
- Windows 3.1 DDK Installation and Upgrade Guide, sections 3.4.5–6
  (https://www.bitsavers.org/pdf/microsoft/windows_3.1/Microsoft_Windows_3.1_SDK_1992/PC29131-0392_Windows_3.1_Device_Driver_Kit_Installation_Mar92.pdf)

## Local metadata-only audit

From the repository root:

    python3 tools/audit-win31-resources.py ~/Downloads/vga.drv > PALRES2.TXT

It uses the existing read-only NE parser. JSON reports image dimensions,
bit depth, strides, mask/row lengths, hot spots, directory child IDs
and declared lengths, font descriptor fields and faces, configuration
metric WORDs and color count. It does not dump pixels, masks, color
values, proprietary string contents or payloads. Unrecognized data
types are inventoried only. Compare results to the known 80 identities,
flags and sizes; reference differences are informative rather than
automatic failures. A recognized structure decode failure, missing group
child, out-of-bounds hot spot or impossible length is reported and
causes nonzero exit. The report is still useful on nonzero exit.
Do not change the existing build, SYSTEM.INI, DRV or VDD for this audit.

## Direction after receiving structural metadata

Generate original shared 96-DPI resources with deterministic tools.
Preserve the ABI layout, control dimensions and strip cell ordering,
cursor semantics (AND/XOR), monochrome and indexed icon variants.
Use an independently authored control palette and art; no payload
extraction in the generator. Keep old donor binding explicitly for
A/B testing; validate new bound NE against its own generated manifest
and retained import/export/segment audits. Remove donor requirement
only for validated original build. Test fresh icon caches, desktop,
splash, cursor shapes, controls, Control Panel colors and stock fonts,
then existing DOS transitions; keep all S3 Enhanced acceleration off.

No native code, OEM VDD or runtime change in v0199.
