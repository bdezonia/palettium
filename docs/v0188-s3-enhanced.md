# v0186–v0188 — S3 Trio64 Enhanced startup experiment

## Native v0185 result

The user-supplied PALLOG (handoff/evidence/v0185-PALLOG.TXT) confirms
Standard startup and shutdown with acceleration enabled: flags 0419h,
BIOS 69h, engine init and reversible smoke passed, Enable0 OK,
zero cursor rejects/mask mismatches and zero point failures.
Engine stage 4, fault 0, submitted 0, status 0400h at Disable;
15031 native fills, 1 native screen blit, 113 engine fallbacks,
BIOS 12h restore returned. Counts are not timing measurements;
there is no visual report or evidence of a drag speedup. Standard
mode is now a native-validated functional acceleration baseline.

## Scope

- v0186 records native evidence and centralizes S3 profile/route
  policy for both GDIINFO and activation. Standard behavior retained.
- v0187 adds separately keyed Enhanced startup-only route: same exact
  original 4 MiB Trio64, same 640x480x8 BIOS 69h and shared host/renderer.
  Require an OEM S3 VDD/grabber configuration and a nonzero Enhanced
  VDD protected-mode API selector from INT 2Fh AX=1684h BX=000Ah
  before even obtaining the aperture adapter. No API calls or hooks.
- v0188 uses the existing 386 cursor mailbox in Enhanced mode,
  records route/selector, and tests negative gates, unchanged
  capability on refusal, selector-before-hardware and shared teardown.

The Enhanced branch explicitly refuses S3Accel=1; a working VDD is
the next unknown, not rendering or engine correctness. No ET4000
VDD, stock VGA VDD, hook, DOS box, focus transition, full-screen
switching or repaint permission yet. This is not a fully working
Enhanced driver until native evidence exists.

## Obtain a working vendor reference first

Use a clone/snapshot of the S3 guest. Install an authentic S3
Trio64 Windows 3.1 driver using its original installer and select
640x480, 256 colors; verify it boots in WIN /3 and exits normally.
A period driver disk is listed at
https://www.dosdays.co.uk/topics/Manufacturers/s3_downloads.php
(S3 Trio32/64 v1.42B22, March 1995, part 911877-032 Rev A).
S3's archived restore note
https://files.mpoli.fi/unpacked/hardware/display/s3/868141b5.zip/restore.txt
lists VDDS3764.386 and S3911GRB.3GR/S3VGA.3GR among Trio64/32
files. It does not establish the correct pairing for any specific
disk. The gate accepts only VDDS3764.386 as [386Enh] display and
one of these exact [boot] 386grabber names, case-insensitive; never
rename files or fabricate INI settings to satisfy the gate.
If the working installer chooses another actual configuration
(including VDDS3.386), provide the original OEM SYSTEM.INI before
trying Palettium. In all cases keep the OEM VDD/grabber, extra
device entries, fonts and related settings unchanged. A nonzero
selector is only evidence of an API address, not proof of identity
or compatibility.

## Native test

Apply over v0185, rebuild:

    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64

In the verified OEM clone, copy PS3T6431.DRV to WINDOWS\SYSTEM.
Save the working OEM SYSTEM.INI, then change only [boot]
display.drv to PS3T6431.DRV and add/adjust:

    [Palettium]
    VRAMKiB=4096
    S3TrialEnable=7641
    S3EnhancedStartup=7642
    S3Accel=0

Clear old C:\PALLOG.TXT, boot WIN /3. If successful, briefly
check desktop colors, window movement, Paintbrush drawing and
cursor; then exit Windows normally. Do NOT test DOS boxes or
Alt+Enter / VM switching yet. Expected log: ENABLE1 OK, S3 ENH
PROFILE GATE OK, nonzero S3 VDD SELECTOR, S3 ENH STARTUP ONLY NO
HOOK, S3 ID/CAPACITY OK, S3 SOFTWARE RENDERER, ENABLE0 OK,
Disable and BIOS restore. If black screen or hang, reset clone
and recover the working OEM INI; send log even on failure along
with the OEM-configured [386Enh] display and [boot] 386grabber
values. No routine map or Standard retest. Next: prove basic
Enhanced startup, then separately turn on acceleration and
implement audited switching lifecycle.

## Host verification

Full test-all: 228 PASS reports; S3 ASan/UBSan pass with LSan
disabled. Negative gate and selector tests, shared candidate mode,
software renderer and shutdown in the S3 hardware mock all passed.
Host C89 syntax and source selection/relocatable link passed.
Native Watcom build and OEM Enhanced startup remain pending.
