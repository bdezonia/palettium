# v0160–v0162 — one Win16 screen host, experimental mode 12h

## Architecture

v0160 removes the separate staged screen lifecycle implementation.
The same PAL_ScreenHost, 20-byte PDEVICE, token validation and screen
DDI bridge now support INDEX8 and INDEX4. The old staged planar facade
is just a test/API compatibility wrapper. The private logical pitch is
320 bytes (physical VGA plane pitch 80). GDIINFO uses one bit per plane,
four planes, sixteen colors. No RC_PALETTE, RC_BITMAP64 or RC_DI_BITMAP
advertisement for planar yet. INDEX8 capabilities remain unchanged.

v0161 links the DOS-verified generic VGA planar backend and fixed16
policy into the native driver. Win16 supplies the same KERNEL A000h
selector, BIOS save/set/query/restore and port/aperture callbacks used
by ET4000 packed modes. Hardware mode setup verifies standard planar
organization, register state and fixed palette before exposing VRAM.
The explicit Experimental16=1 request goes through the same Enhanced
OEM/VRAM/permit checks as Experimental800=1. The two requests are
mutually exclusive. Default and existing packed configuration preserved.
Style-1 remains read-only; style-0 rejects a changed advertised mode.
No public screen on failed setup or publication; same cursor binding,
DDI dispatch and Disable. Foreground invalidation discards saved-under
cursor data; no packed bank cache to invalidate in planar mode.
VDD restore/switch behavior is not established for this mode.

v0162 exercises actual native-shaped exported entry points with
INDEX4, planar DDB, ROP3, DIB, text, pen/brush realization, Output
and cursor. Shared screen admission refuses wrong mode/shape/tokens;
dynamic palette exports are inert for fixed16. Startup stage logging
identifies failure (1 BIOS, 2 layout, 3 graphics registers, 4 palette,
5 storage, 6 successful backend startup).
No new raster algorithms or depth-specific rendering pipeline.

## First actual Win16 test (experimental)

Use a disposable 86Box snapshot; retain tested v0159 PET4K31.DRV and
SYSTEM.INI backup so DOS recovery is easy. Build normally:
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv

Keep the existing tested Enhanced configuration (512 KiB ET4000AX,
VDDTLI4.386 and V7VGA.3GR, EnhancedStartup=4402, EnhancedHook=4403,
EnhancedRepaint=4404, EnhancedRuntime=2). Under existing [Palettium]:
    Experimental800=0
    Experimental16=1

Install PET4K31.DRV and boot Enhanced mode. The first objective is
desktop activation and correctness, not timing. Planar scalar fallback
is expected to be slow. No DOS/full-screen switching on the first test.
Check 640x480, menus, text/icons, cursor, simple filled shapes, basic
Paintbrush draw/select and normal shutdown. Test further only if the
desktop is stable. Capture log and screenshot if any rendering issue.
Expected log: v0162, GDIINFO PLANES=0004 BITS=0001 WIDTH=0280 HEIGHT=01E0,
BIOS REQUEST/ACTUAL=0012, PLANAR STARTUP STAGE=0006,
PDEVICE BPP=0004 WIDTH=0280 HEIGHT=01E0 PITCH=0140,
ENABLE0 RETURN=0001 and BIOS restore on shutdown.
If failure, recover PALLOG.TXT from DOS, restore v0159 or disable
Experimental16 and re-enable Experimental800 to return to prior mode.
User prefers no map uploads unless build/audit failure or other
concrete diagnostic reason. Do not request routine Standard test.

Host simulations do not establish Win16 ABI, protected-mode planar
VDD behavior or actual VGA performance. No new DIB/huge capabilities
until GDI negotiation and native behavior verified. After successful
activation, test representative functionality and later optimize VGA
plane spans/latches and work toward S3 backend.

Final validation: clean test-all PASS (204 PASS reports); both planar
host and native wrappers pass ASan/UBSan. Evidence under handoff/evidence.
