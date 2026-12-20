# v0300 — physical scanout state and startup trace

## Native evidence correction

The v0298 status bar reads `D5:D5 ggGGgGgG-rRrrrrRr`. The first red
letter is lowercase. The uppercase red letters are the second and
seventh positions, yielding 42h. The earlier 82h transcription in the
v0299 notes was wrong. All eight screenshots supplied across v0291–v0298
have the same red glyph pattern. Decode each against its build. In
v0298 the low nibble records the terminal refusal and the high nibble
means System_Exit returned OK after entry restore and release. The
driver reported that path completed during a failed startup. A normal
desktop exit and repeatable DOS operation still need native testing.

The first invalidating owner operation in v0298 was an OUT to 03D5h
with CR35 selected. Neither its requested value nor its changed bits
are recoverable from this screenshot. BOOTLOG(20261220-060435).TXT
is 779 bytes and ends at LoadSuccess = DISPLAY.drv, during INIT=Display.
v0299 was delivered with exact-repeat handling. No v0299 native result
was supplied before this batch.

## Mapping and restore

The ET4000AX data book assigns CR33 bits 0–3 to display/cursor start
and CR35 bits 0–4 to vertical scanout fields. The CPU plane/bank
translation uses neither group. CR35 bit 6 affects read-modify-write.
The ET4000AX owner and its context restore now share the same two masks.
See the [ET4000 data book, CR33](https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf#page=131)
and [CR35](https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf#page=136).

With an existing verified control profile, close exposed pages before
the original OUT. After it, check Misc, selector, full data readback
and bank. For CR35 accept the requested byte or its documented
protection result with the old low timing nibble. Keep the observed
byte in the physical shadow. The immutable entry image retains the
original value. A change to any other bit still invalidates the owner
epoch. A subsequent page grant goes through the existing page route.

The context path verifies the remaining extension inventory before
replaying changed scanout fields under blanking. It temporarily clears
CR11 protection for CR35, verifies each write and restores protection
and the selector. A failed replay cannot publish an owner. The original
bank-only restore API continues to require exact inventory agreement.
IBM VGA and OS page/lifetime policy have no ET4000 register rules.

## Host capture

The optional raw build and matching pack flags select a dedicated emulator
COM2 at 02F8h. Leave the port free of other devices and guest applications.
The driver buffers events in resident memory and sends them at the first
terminal boundary, then emits exit callback results. It programs 115200
8N1 during each burst, polls with a finite limit, and restores the
previous UART divisor, line control and interrupt enable. A missing or
stalled UART ends collection. The card continues to report on its LEDs.
There is no DOS filesystem I/O. Serial capture is absent from ordinary
builds and from the existing ISABugger-only build.

All numbers in the host file are hexadecimal. A V 0300 header identifies
the build, freeze reason, number of older records omitted (including
repetitions) and number of subsequent events omitted. Up to 256 event
groups ending at the first loss and 256 after it are retained. Without a
loss the most recent 256 groups are retained. Consecutive identical
events are counted. Treat a missing Z as an incomplete dump.

| Record | Fields and meaning |
| --- | --- |
| R, W | Port, original byte, state, repeat count. State bit 0 means a valid map, bit 1 means pages exposed, bits 2 and up hold the configuration enum. FF means no map object. |
| I | Port, original indexed OUT word, width, repeat count. W rows show the observed bytes of that instruction. |
| B | Port and value from an existing verification read. No additional hardware probe. |
| L | First loss. Port, index in the high byte and retained prior in the low byte, loss reason, count. Prior is meaningful for a qualified indexed refusal. |
| F | Prospective closure failed. Port, requested value, width, count. Hardware OUT was withheld. |
| P | Page callback entry. The page is in the first field. |
| K | Frozen left display, right display, green bank and initial red bank. |
| D | Refused page, route diagnostic, 24-bit layout diagnostic when available. Emitted independently of buffer overflow for a classified resolver failure. |
| Z | End of buffered events. |
| T | Terminal control number, internal return code, runtime flags, map phase and current red bank. Flags 01 booted, 02 failed, 04 entry restored. Controls 04, 05 and 06 are Sys_VM_Terminate, System_Exit and Sys_Critical_Exit. |

Use the first L and its preceding original I/O and readbacks to reconstruct
what changed. Use the following I/O and D to determine which changes
actually preceded a page request. A T record for control 05 with flags
04 and red 42 is consistent with a completed restore after a startup
refusal. The diagnostic never grants a page.

## Validation

The host `make test-all` suite passed. The video-register target printed
147 PASS results. The native VDD target printed 17 PASS results and the
packer ran four synthetic tests. The system-platform test drives actual
owner I/O dispatch, page admission and System_Exit in the host model,
including modified CR33/35 followed by entry register, VRAM, BIOS
metadata and release checks. Other cases exercise a suppressed CR35
write, failed protection unlock, incompatible configuration, trace window
overflow and a stalled UART. The GNU 32-bit resident graph links the
serial lab for both board selections. Open Watcom packing of the real
v0300 image and the 86Box boot are pending.

The original v0298 screenshot and matching BOOTLOG are preserved under
handoff/evidence as v0298-status-original.webp and v0298-BOOTLOG-060435.TXT.
