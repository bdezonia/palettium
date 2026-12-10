# v0218 — per-VM VGA indexed port state

The accepted v0216 address evidence and v0217 guest byte service
remain the basis. This host-only milestone connects the saved
register/hidden-phase images to private port I/O. No new native
utility or production driver change.

## Shared design

vga_guest_ports.[ch] operates directly on the existing
PAL_VgaRegisterState and PAL_VgaAccessState. No duplicate register
file, palette, selector tracking or AC/DAC phase tracker. Accepted
events use pal_vga_access_observe in actual bus order.

The base model returns an explicit success/refusal, with no
image or output modification on refusal. The owner-gated wrappers
reuse the same PAL_VgaGuestMemory binding and permission check
as memory operations. An incoherent hidden phase invalidates
the saved image and revokes saved permission. All private access
must be serialized with ownership changes, and no unsupported
request may be silently consumed.

## Supported subset

| Port group | Read | Write |
| --- | --- | --- |
| 3C4/3C5 sequencer | base index and registers | index; screen blank only in SR1; map mask, character map, memory mode |
| 3CE/3CF graphics | all base indices/data | all 9 base registers, implemented-bit masks |
| 3B4/5 or 3D4/5 CRTC | active pair, base 25 registers | index; cursor/start address 0A–0F |
| 3C2/3CC miscellaneous | 3CC | only color/mono I/O select and RAM enable changes |
| 3C0/3C1 attribute | index/data | index and supported attributes; palette requires PAS clear |
| Active 3BA/3DA | caller-supplied virtual status | no feature/IRQ changes |
| 3C6/3C7/3C8/3C9 DAC | ordinary six-bit DAC, qualified directions | address and data with explicit commit policy |

Reads of 3C8 are restricted to the complete write-address
boundary, not guessed during read cycles or a partial RGB write.
The active status port resets the AC phase only on a successful
supplied virtual status read; no real retrace polling. Mode-control
AC10 writes, sequencer reset, timing and IRQ writes, feature/PEL
mask writes, unknown registers/ports and chipset extension
protocols are not implemented. Reserved bits in supported writes
are preserved from captured readback. No arbitrary BIOS mode
set emulation or clock/timing validation claimed.

Indexed word OUT is accepted only for the known active SR, GC
and CRTC index/data pairs. Low byte is selector and high byte
data. A rejected data write rolls back the selector; no event
is consumed. Word DAC/AC and arbitrary port-width accesses refuse.
The VMM adapter must not split an unknown word access blindly.

## DAC policy

The earlier native ACCESS tests demonstrated continuation for
partial DAC writes but intentionally did not distinguish component
commit from full RGB triplet commit. The model therefore requires
an explicit policy for DAC data writes, either immediate-component
or buffered-triplet. Both reuse the existing tracked pending prefix;
readdressing abandons an incomplete buffered triplet, while
previously committed immediate bytes remain. Unknown policy
refuses write-data events. This is a capability, not a guessed
chipset workaround. Do not assign native default until measured.
No hidden DAC extensions or arbitrary PEL mask writes.

## Evidence and integration

Host tests cover exact selector/data readbacks, reserved bits,
color/mono selection, active status and AC phases, palette PAS,
both commit models including incomplete writes and wrap at 255,
word-write rollback and nonmutating refusal. The actual owner
manager regression changes a background VM's register state via
port transactions, not direct edits; the memory decoder consumes
those new registers. Background access touches no physical ports
or apertures; granting hardware to the guest restores its changed
memory and register state and resumes incomplete AC/DAC writes.
Private storage faults still revoke only the affected VM.

Reference behavior (original implementation, no borrowed code):
IBM VGA/XGA Technical Reference, May 1992 preliminary draft,
VGA Function pp. 2-41 onward (register groups, reserved bits,
indexed addressing) and 2-104–2-106 (DAC cycles):
https://bitsavers.trailing-edge.com/pdf/ibm/pc/cards/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf

## Next

Extend the explicit board capability boundary for ET4K bank and
KEY state; synthesize VM timing and integrate the public VMM
trap/mapping adapter. Before enabling native guest port emulation,
qualify reserved-bit readback, DAC commit policy and chained
post-write latch retention in one focused batch. Existing native
v0216 ADDR qualification remains accepted; PALVCTX stays v0216.
No additional native test at this host milestone. No VESA, no
S3 OEM acceleration debugging, preserve reusable C89 architecture.
