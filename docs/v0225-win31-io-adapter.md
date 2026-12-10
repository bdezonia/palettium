# v0225 — Windows 3.1 VMM scalar I/O boundary

## Documented contract

The native VMM I/O callback supplies a VM handle in EBX, decoded
operation type in ECX, port in EDX, output payload in EAX, and a
client-register frame pointer in EBP. On input the handler returns
the appropriate accumulator data. The period Windows 3.1 reference
(Norton, Appendix F, Simulate_IO, pp. 362–363) identifies bit 2 as
OUT, bit 3 as word, bit 4 as dword, bits 5–8 as string/REP/address
size/direction flags; upper word is relevant to string I/O.
The earlier Microsoft DDK confirms the register and accumulator
conventions; matching native SDK/loader validation remains required.

The original `pal_vmm_io.[ch]` code in the Win3.1 VxD directory
accepts a C89 scalar envelope with copied EAX, EBX, ECX and EDX.
It is NOT a client register frame, an assembly stack layout or
a directly callable ring-0 procedure. Host unsigned long values
are checked against the native DWORD range. The port must fit 16
bits. Only three exact ECX values are considered:

| ECX | Operation | Routing |
|---|---|---|
| 00000000h | byte IN | shared guest port read |
| 00000004h | byte OUT | shared guest port write, AL only |
| 0000000Ch | word OUT | shared atomic indexed write, AX only |

EVERY other bit pattern is unconsumed, including word IN, dword,
string, repeat, address-size, direction, upper-word and reserved
flags. Word OUT to FFFFh is refused; do not wrap the port number.
The shared model recognizes a narrower set of actual ports and
values, so syntactic acceptance does NOT imply guest support.
Byte IN replaces AL of the envelope only after successful private
dispatch, preserving the other bytes. OUT and all non-handled
cases leave the envelope unchanged. This does not claim that the
native callback's EAX high bytes mirror client EAX. The future
assembly bridge must follow the native return-value contract.

Do not use Simulate_IO as a blind fallback: it decomposes complex
operations and reenters the handler. There is no assurance that
an earlier component can be rolled back when a later one refuses.
The already-qualified indexed word write uses the existing atomic
selector/data service, with no new chipset-specific decoding.

## Lifecycle and routing

Deliver a current trap synchronously while the platform holds its
serialized domain over registry, owner, mappings and all producers.
Do not queue or replay raw EBX or an unqualified trap frame across
lifecycle changes. Resolve handle at delivery; use current generation.
The platform supplies a pure stable association lookup returning a
reference and the bound PAL_VgaGuestVm. Unknown VM, non-runnable
state, no private grant, missing or stale association, wrong slot,
owner or backing identity are denied. Recheck registry grant after
lookup. The dispatcher also checks its own binding and image.
This is logical policy, not an I/O permission bitmap or page fence.

If the VM currently owns the physical grant and the scalar syntax
is accepted, emit NEEDS_PHYSICAL without doing any I/O or returning
fake data. Later foreground handling must revalidate grant and port
policy, track hidden state and scratch evidence, and apply qualified
physical operations. This outcome authorizes nothing by itself.
No lower-level hardware access, callback to perform physical I/O,
clock sampling, direct client-frame manipulation or instruction
retirement is present. Status uses the pre-rebased per-VM model;
clock progression remains the platform's responsibility.

| Result | Meaning |
|---|---|
| HANDLED | Private event consumed completely; byte IN result present |
| DENIED | Unknown, non-runnable, non-private or mismatched binding |
| UNSUPPORTED | Unrecognized encoding or unsupported private event |
| IMAGE_FAULT | Private snapshot damaged and grant revoked |
| NEEDS_PHYSICAL | Live owner requires separate checked physical path |
| BAD_FRAME | Missing envelope/adapter or malformed scalar range |

Only HANDLED is an instruction-completion candidate. Non-handled
outcomes are NOT VMM ABI return codes. In particular no assumed
carry flag meaning, arbitrary EIP increment, synthetic success
or pass-through is assigned to them. Future native hook must
establish how to safely defer/stop a VM for unhandled operations
and handle rollback/partial trap installation before installing
any hook. Returning an arbitrary accumulator to VMM as though
the input completed is unacceptable.

## Host validation

The production adapter is compiled in Makefile.videoregisters
with the existing registry, owner, actual VGA guest dispatchers
and independent hardware mock. Both qualified 86Box profiles
are exercised. For each, all 65,533 non-admitted low-word IOType
encodings are refused, alongside representative nonzero high
words, malformed ports and 64-bit-host overflow. Tests check
unchanged envelope, image, lookup counts and hardware counters;
unknown, creating, suspended, stopped, destroyed and reused
handles; absent, wrong-slot and stale-generation associations;
byte/word masking, preserved upper accumulator, atomic rejected
word write, status without and with explicit time rebase, ET
bank access and KEY refusal; partial buffered DAC triplet across
suspend and real physical restore; private damaged-image fault
revocation. No VMM port traps are installed.

No Windows/DOS runtime binary, proprietary VDD or grabber,
configuration, hardware qualification or resource changes.
No new native test. PALPROBE remains separate, pending loader
qualification.

## References (interface facts only; original implementation)

- Peter Norton, Writing Windows Device Drivers, 1992, pp. 145–146,
  327 and 362–363 (I/O trap and Simulate_IO):
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide,
  Install_IO_Handler / Install_Mult_IO_Handlers / Simulate_IO:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- David Thielen, Writing Windows Virtual Device Drivers, 1993,
  ch. 6 (I/O permission maps, local/global trapping):
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Microsoft KB Q75008, Virtual Display Device I/O Trapping:
  https://jeffpar.github.io/kbarchive/kb/075/Q75008/

Next: mapping and fault policy, distinguishing private VGA byte
emulation from linear mapped backing and exclusive real hardware.
Define ordering/rollback of port traps and aperture mappings around
owner switches before binding OS services. Avoid speculative
native trap installation or pretending CPU memory instructions
can be retired by a page-number-only callback.
