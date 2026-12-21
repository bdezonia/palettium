# v0307 — text attributes and font access on Windows exit

## Native evidence from v0306

The standalone RETURN command passed on the 1 MiB ET4000AX. It verified
the graphics-to-text sequencer reset, CR3F repeat, full VRAM, four
latches, attribute phase, palette and DOS text restoration. Its A000 check
was marked SKIPPED. The v0306 command ended its text qualification before
the firmware's attribute and font operations. [DOS report](../handoff/evidence/v0306-PALVCTX.TXT)

The operator observed a working Windows desktop, exited and ran VER once.
The VM crashed shortly afterward when the mouse moved. This has also occurred
on some earlier exits. The BOOTLOG reaches Program Manager and final USER
initialization and matches the preceding run byte for byte. The independent
serial header identifies build 0306. [Boot log](../handoff/evidence/v0306-014240-BOOTLOG.TXT)

| Evidence | Interpretation |
| --- | --- |
| Q E3 01 0F 80 00 0B | Latest reset began from graphics, finished all eleven writes and returned to stable configuration. |
| 45:16, green 00h, X 03C0 16 00 05 | First loss was a zero data write to AC16. |
| Subsequent original I/O | AC17=00, KEY 01/Misc 67/29, SR02=04, SR04=07, GC05=00 and GC06=04, then an A000 page request. |
| D 00A0 7503 451600 | The VDD refused that page with the earlier ownership loss recorded. |
| T 0005 and T 0006, both 00 04 03 42 | System_Exit and Sys_Critical_Exit returned success. The VDD reports the entry image restored after the earlier refusal. |

The serial file includes the Z trailer and both shutdown records. It
contains no measurement of DOS mouse events after VMM exit. The trigger
for the delayed crash remains open. [Serial trace](../handoff/evidence/v0306-serial.log)
and [status at DOS](../handoff/evidence/v0306-193501-status.webp).

## Scope of the change

The system-only AX backend now recognizes the observed AC16/17 zero
repeats after a verified text reset. Existing common VGA logic closes
pages, checks the selected attribute and its physical prior, forwards the
original write once, and checks readback and phase. The KEY disable
sequence requires both repeats, an intervening Misc read, the exact
text sequencer and GC settings, and verified live controls.

After that disable transaction, the backend admits the bank-zero text
and plane-2 font layouts through the existing VGA row mapper. A change
between them fences exposed pages. An intermediate decoder cannot authorize
an A000 mapping. Unsupported bank changes and snapshots requiring KEY keep
their previous refusals. The shared Windows and VGA implementations need
no changes for this step.

The extended DOS RETURN probe uses independent memory and latch passes.
It reads the even and odd text bytes at B800, changes to the traced font
layout, reads A000 and writes two plane-2 bytes across a 4 KiB boundary.
After restoring text addressing it checks the text pair again. The full
1 MiB comparison expects changes only at those two bytes. The latch pass
performs the register sequence without aperture accesses during that
sequence and checks its original four latch bytes separately. The probe
uses a controlled return to the text layout after the font test. The
v0306 Windows log ends at the first font page demand and does not show
what Windows would have done next.

The native goal remains a clean Windows exit followed by stable DOS
operation with ordinary input. Use the [v0307 test procedure](../handoff/HANDOFF-v0307.md).
