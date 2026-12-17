# v0260 — conditional direct latch readback

## The issue and architectural decision

v0259 correctly invalidates scratch evidence whenever a physical page
becomes writable. Normal VGA mode-1 latch capture would overwrite a
four-plane row whose original bytes are now unproven. Reserve a row
only if its reachability can actually be excluded across each admitted
bank and CPU mapping, not merely because the row is offscreen.

Some VGA-compatible controllers expose the selected latch via read-only
CRTC index 22h, selected by graphics register 04h. See Chips and
Technologies 82C455 data sheet, CRTC latch readback register; Video Seven
VGA technical reference, latch readback. This is NOT established by the
ET4000AX databook, which omits CR22 in its CRTC index inventory. Nor does
selector echo establish implementation. Treat as optional board
capability, not generic VGA behavior.

A qualified direct read eliminates the *capture* scratch reservation
entirely. Restore uses the already existing mode-1-compatible staging
path with real row bytes in the saved image. No assumed blank VRAM,
no new guest protocol, no changes to the PM driver or pixel renderer.

## Implementation

- `pal_vga_read_latches_cr22`: choose active CRTC via miscellaneous
  output; save both selectors and GC04; select CR22; select each latch
  through GC04; read bytes, restore GC04 and selectors with readback.
  No aperture access, CRTC data write, AC or DAC access. Caller must
  be blanked and qualified.
- `pal_vga_context_capture_direct`: fence/accurate hidden state as usual;
  snapshot standard registers and blank; read latches before any VRAM
  read or chipset inventory; capture extension registers; copy all
  planes without aperture writes and independently compare backing in
  a second read-only pass (shared with startup capture). Restore is
  unchanged and repairs the staging row with real saved bytes.
  The original physical latches are no longer resident after the
  memory copy; the owner must remain revoked until restore.
- Resident context chooses direct capture only if scratch is unknown
  AND its explicitly qualified capability is enabled. Bind initializes
  it to zero. No real board enables the option in this release. Failed
  capture is a hardware fault; no speculative fallback or grant.
  Unqualified boards retain v0259 refusal on unknown scratch bytes.

## Targeted qualification (DOS, not Windows)

Build `sh dos/build-vctx.sh` and copy the fresh
`build/dos/PALVCTX.EXE` into a disposable, confirmed ET4000AX 86Box DOS
VM. Exit Windows entirely and start in ordinary mode 03, 80x25 page 0.

    PALVCTX LATCHREG ET4K 1024

Change 1024 to the actual 256/512 KiB capacity when necessary.
For a separately confirmed base VGA board: `PALVCTX LATCHREG 256`.
This is destructive to graphics VRAM, like the earlier PALVCTX suites;
the program restores BIOS text page/cursor. Save PALVCTX.TXT even if
the test fails. Header for legacy suites stays v0221; this suite adds
"LATCHREG build v0260" to identify the new EXE.

Independent plane patterns, physical aperture latch loading, preceding
register inventory, CR22 reads, existing write-mode-1 latch oracle
and full VRAM comparison. BIOS text, planar and chain4 modes, plus
ET4000 packed mode. ET4K includes two distinct patterns in each of
enabled KEY and the candidate full-disable sequence (observational,
as in QUAL). A 16/16 result is necessary evidence for that board and
tested cases, not a universal proof for all modes, KEY sequences or
chips. Native runtime qualification must include admitted ownership
and extension state before enabling the capability. A missing register,
wrong bytes, or disturbed oracle is useful negative evidence.

## Next decision

If CR22 is absent or unreliable on the primary board, do not extend the
probe ad hoc or force it on: pursue a real system scratch reservation
and DOS owner solution with exact mode/bank reachability and documented
VDD semantics. The normal scratch-based path remains intact. If
supported, qualify the native-owner sequence and capability policy
before attempting installation. No production independent VDD is
built here. Standard working renderer and original resources unchanged.
