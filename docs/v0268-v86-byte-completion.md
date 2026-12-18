# v0268 — bounded V86 byte instruction completion

The next step after v0267's prospective scratch admission is **not**
to turn MEDIATE into a successful map. The processor must finish the
actual faulting instruction exactly once, without exposing another
page or losing the owner's hidden latch state.

## Native ABI evidence and limits

* Peter Norton et al., _Writing Windows Device Drivers_ (1992),
  Hook_V86_Page, printed p. 326:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=337
  The callback receives page number in EAX and current VM handle in
  EBX; EBP is not the client register pointer. Returning normally
  retries the instruction unless its saved state is changed.
* David Thielen, _Writing Windows Virtual Device Drivers_ (1993),
  printed p. 38:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf#page=57
  For an emulated write to a hooked, protected page, the example
  discussion requires moving the saved client IP beyond the instruction
  to avoid another fault. It refers readers to VMEMTRAP. It also
  describes obtaining VM PTEs with _CopyPageTable.
* Thielen (1994), printed pp. 31–32:
  https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1994.pdf#page=50
  The VM control block starts at the VM handle, with high-linear base
  at +4 and client-register pointer at +8 (32-bit fields). High-linear
  VM aliases are stable even on VM switches; the V86 translation uses
  segment*16 + low offset + high-linear base.

* Thielen (1993), printed pp. 48–49:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf#page=68
  Describes the 32-bit client register record. Candidate byte offsets
  derived from its field widths (hexadecimal): GPRs DI=00, SI=04,
  BP=08, BX=10, DX=14, CX=18, AX=1C, SP=30; IP=24, flags=2C;
  segment low words CS=28, SS=34, ES=38, DS=3C, FS=40, GS=44.
  The slot at 0C is the push-all stack placeholder, **not** client SP.
  Error field at 20 and alternate frame starting at 48 are not
  interpreted by this patch. These candidate offsets give the next
  native probe a falsifiable expected layout, not authorization
  to modify an unqualified frame.

These are period interface references, **not** proof that a particular
native callback's saved registers may be modified safely. No assumed
EBP, CR2 read, arbitrary native pointer dereference, synthetic success
or outbound V86 register publication is introduced in v0268.

## Shared CPU layer

`include/rg_v86_byte.h`, `common/rg_v86_byte.c` are OS/chipset-neutral.
They decode a normalized V86 register snapshot with a trusted byte
fetch function. No memory event is performed by the decoder.
The initial grammar is deliberately small:

* A0/A2 (AL, absolute 16-bit offset);
* 88/8A (byte register to/from memory), all 16-bit ModRM addressing
  forms and all eight byte registers;
* C6 /0 (immediate to memory);
* at most one segment override (ES/CS/SS/DS/FS/GS). Default SS for
  BP-based forms, DS otherwise, including ModRM direct displacement.

Signed disp8 and disp16 are reduced modulo 65536; native host integer
size is immaterial. Address = segment*16 + effective offset, only
when below 1 MiB (independent of A20). All code bytes are fetched
individually, with exact CS:IP and no IP wrap, no speculative next byte.
Unknown opcodes, second prefixes, register-only ModRM, invalid C6
group, width/REP/LOCK/address-size overrides, TF, RF, non-V86 and
malformed normalized state refuse. Multi-event, word/dword, string,
RMW and arbitrary x86 emulation are intentionally **not** implemented.
The normalized snapshot must be the actual V86 restart state and
caller must prove no debug/watchpoint or interrupt-shadow semantics
have to be reproduced. In particular, the native experiment must
record whether fault-frame RF is set; do not silently ignore it.

A successful request gives exactly one address, direction, source
byte or target register, and instruction length. Completion after a
successful byte event changes only the exact destination register
byte (preserving upper bits) and IP. It cannot fail inside the normalized
frame. It is a precondition that the adapter can publish the result
to the exact native client state or take terminal disposition.

## Windows private-page adapter

`pal_win31_page_instruction` now classifies the page and current
registry lifetime ref, restricts code fetch to conventional RAM
below A0000h (caller still must prove actual PTE/alias and RAM), decodes,
matches decoded address to the reported fault page, and calls the
existing `pal_win31_page_byte` once. That call resolves the exact
private image binding, invokes the real VGA-family model (including
read latch load, write preservation and backing faults), and performs
no physical access. RETIRED is only the completed normalized
instruction, not native callback success. Every nonretired result
leaves the supplied frame unchanged; a backing failure may quarantine
the image. Mapping serialization and no reentrant/mutating callbacks
are mandatory. No retry of a failed or partially executed event.

The native physical-owner callback remains unchanged. Native
`pal_vdd_page_resolve_native` still succeeds only for qualified DIRECT
mapping. No new native object inventory or installed binary. This is
real private model completion, **not** proof of native retirement or
transparent full-capacity DOS physical ownership.

## Evidence and required next milestone

Host exercises 2,688 combinations of segment selection, ModRM memory
address form, byte register and direction (plus every truncation point),
all excluded leading opcodes, immediate, absolute, wrap and bad frame.
Both actual IBM/ET4K private image dispatch tests exercise read/write
and exact register/IP publication against their model backing; stale
lifetime, wrong page, physical owner, VGA code fetch and backing image
failure cannot falsely retire. The independent VDD context tests retain
direct-only owner route. See handoff/VALIDATION.md.

Next: qualify the **actual Win3.1 Hook_V86_Page client access and
retirement** in a controlled test, not through production VGA. Use
the existing V86 hook/PTE/lifecycle probe infrastructure. Choose a
disposable owned test page; execute known one-event MOV sequences
from separate conventional RAM in a controlled V86 test program.
Obtain/validate VM control-block client pointer and exact 3.1
client-register layout from DDK, prove current VM and code high/low
alias/PTE identity, frame IP/flags and lack of debug shadow, observe
code bytes and fault page/direction from the decoded opcode, publish
only changed client fields, verify no duplicate fault and next
instruction executed once. Capture both read and write outcomes and
refusals, preserve/revoke probe mappings on teardown. No production
VGA mediation until this independent native evidence exists. Then
bind the same CPU completion to a genuine live owner byte/latch/scratch
transaction (account for exact canonical row and preserve scratch
across the event). Expand instruction classes only after event ordering
and fault semantics are defined. No permanently reserved VRAM and no
Windows-level board-specific decoding.
