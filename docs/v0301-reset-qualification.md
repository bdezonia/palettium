# v0301 — DOS qualification of the stock display setup sequence

## What the v0300 run established

The header is V 0300, reason 02. COM2 transmitted data. The header
reports 68h older events omitted and 3Ch later events omitted by the
resident recorder. Separately, the submitted file is exactly 8,192
bytes and stops mid-record. There is no D, Z or terminal T record in
the file. The cause of the incomplete host file is undetermined.

| Lines of v0300-071001-serial.log | Observed operation |
| --- | --- |
| 34–43 | The owner selects AC index zero, performs the extension KEY sequence and selects SR00. The owner state is 01h immediately before the reset request. |
| 44–68 | SR00 receives 01h. The state at the original data OUT is 0Dh, after prospective preparation. The epoch is still valid, pages closed and the configuration blocked. SR01–04 receive 01/0F/00/06, then Misc receives E3h. |
| 69–118 | CR34, CR31, SR06 and SR07 receive 08/00/00/FC. SR00 receives 03h and reads back 03h. The configuration remains blocked. |
| 137–144, 245–252 | CR35 and CR33 receive zero. The owner verifies these accesses without recording a loss. |
| 253–257 | The owner selects CR3F, then writes zero to 03D5h. The observer retains reason 05, an unrecognized extension. The 00 low byte of the L record does not establish a prior CR3F value for this loss class. |
| 258 onward | GC programming, bank and palette activity continue with state 0Ch. |

The screen shows D5:D5, green 3Fh, red 42h. Red 42h is the driver's
restore/release-path result after the startup refusal. The reboot seen
during floppy access in the preceding session remains unexplained.
The latest BOOTLOG is identical to the preceding 779-byte log and ends
at LoadSuccess = DISPLAY.drv. Desktop startup and normal DOS exit are
still pending. The original screenshot, boot log and partial host trace
are preserved under handoff/evidence.

## Why test in DOS

The generic VGA reset path currently requires a qualified board,
sequencer blanking and verified readback on release. The ET4000AX
profile does not certify that a standard register refresh covers all
reset effects. The observed SR01 value clears the sequencer blank bit.
Accepting the later CR3F write by itself would leave the earlier gate
blocked. A Windows retry cannot identify which unobserved state survives.

PALVCTX RESET ET4K 1024 exercises two cold-DOS BIOS starting layouts.
The text-mode case uses bank 00 and the planar-mode case uses 11h to
expose a silently reset bank. It writes and verifies a known 1 MiB
plane pattern before the sequence, reloads four distinct latch bytes,
and verifies those bytes by the existing CR22 probe. It stages a
partial DAC write and AC data phase, clears PAS, releases sequencer
blanking, and runs the KEY, synchronous reset, SR01–04 and Misc
operations. The selected extended controls receive their measured
entry bytes. The report gives the values for comparison with Windows.

After releasing reset, it samples the controls, including CR3F. It
tries the observed zero OUT only if both entry and post-release CR3F
read as zero. It observes bank, indexed extension values, and latches
before any aperture read. It checks AC/DAC continuation and compares a
reversible AC16 write before and after reset. On a compatible inventory
it programs the observed GC00–08 bytes and checks a known A000 byte in
each plane, on the existing bank, before re-enabling KEY. It records accessibility
before issuing another KEY enable. It then checks the re-enabled
extension inventory and compares every byte of the four planes under
the verified reference mapping. Both cases use the existing BIOS text
recovery. This is a destructive VRAM test in a backed-up disposable
DOS VM. It creates PALVCTX.TXT in the current DOS directory.

A discrepancy identifies a requirement for the VDD's release-time
checks or handback. A pass covers these two sequences on this
adapter. Guest VM ownership and switching require separate evidence.
The probe omits the intervening CRTC timing table and subsequent
full palette setup from the trace.

## Traced VDD

Future COM2 captures put K and D near the header. G, when present,
contains the first retained blocked standard request (port, index,
requested byte, prior byte). X contains the first lost operation's
port, index, transferred byte and reason. The chronological ring,
including its original L record, follows. Z still terminates the dump,
and T is sent as terminal callbacks complete. The mapping policy and
shutdown implementation are the v0300 policy for this batch.

## Host evidence

The C89 DOS test double passes both cases, including the live bank
check. Injected loss of KEY-controlled write access, AC phase, DAC
continuation, a latch, a high VRAM byte, or an extension control is
detected. A nonzero entry CR3F skips the zero write. Wrong capacity and
Windows execution are refused. See handoff/evidence/v0301-RESET-host-model.txt
for model output. The native VDD host checks and four synthetic packer
tests pass. Open Watcom compilation and real DOS execution of the new
probe are pending.
