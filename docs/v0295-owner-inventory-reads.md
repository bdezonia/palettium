# v0295 — checked physical extension reads

The v0294 ET4000AX trace shows C5:D5 green 34h red 82h. The first
retained loss is an active CRTC data read at 03D5h with CR34
selected. Green is the index, not the returned byte. The earlier
KEY interruption is no longer the first loss. This trace alone
does not reconstruct the intervening bus sequence or establish
that the byte matches the restored inventory.

BOOTLOG(20261220-050529).TXT matches the preceding timestamped
779-byte log. DISPLAY.drv loaded, with no INITDONE=Display.
Under v0294 red 82h means freeze reason 2 and System_Exit returning
OK with runtime.failed set. This combination is surprising given
the restore and release gates. It cannot establish successful
handback or explain the previous reboot. Preserve the native trace
and keep the backed-up disposable VM procedure.

## Scope

et4k_capture_extensions already inventories CR32 through CR37 and
SR06 through SR07. et4k_restore_extension_bank checks these fields
before restoring the bank. The owner now compares the original IN
against that seeded image on the selected 1 MiB ET4000AX profile.
Check full Misc and the actual selector using the existing resident
readback path. Do not select a register, read the data port again,
update the inventory or mark any extra VRAM as exposed.

The platform-neutral extension callback distinguishes contradictory
read evidence from unsupported operations. C6 indicates a known
read whose data or readback failed verification. C5 still identifies
unknown extension reads. D5 remains possible on extension writes.
This does not extend to AC16, other untracked selectors, arbitrary
configuration writes or guest emulation. No Windows-side chipset
rules, startup grants or teardown changes.

Host tests exercise both IOAS settings, the KEY pair with a Misc
read, all eight indexed bytes before and after A000 admission, the
returned accumulator, bus counts, unchanged coverage, registers
and latches, and refusal on changed data, selector or Misc. Base
VGA and unsupported ET indexes still refuse. Native run pending.
