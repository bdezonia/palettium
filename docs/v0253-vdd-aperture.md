# v0253 — private system-VM protected-mode aperture

## Decision

Keep the new PM access boundary narrow: a single 64 KiB,
byte-granular, 16-bit writable data selector into the existing
system VM high linear alias of the VGA A0000–AFFFF aperture.
The selector is private to Palettium's future Win16 producer,
not KERNEL's shared `__A000H`. It does not depend on ET4000
bank encoding, VGA plane selection, S3 registers, VESA, nor
independent physical mappings. VGA plane/bank access semantics
stay inside the existing hardware backend. This is a candidate
Win386 mechanism, not yet an established native PM contract.

Using the existing high alias has an important advantage over
a separate permanent physical-to-linear mapping: the V86 fence
already operates on that VM's hooked aperture. Clearing present
in a descriptor is not a sufficient fence because a previously
loaded segment register may retain the descriptor cache. The
mapping must also be denied. Do not overwrite Windows' global
selectors, directly modify the LDT memory, or map an additional
session-lifetime physical alias.

**Unresolved:** Windows may not permit a PM application to
dereference this high alias. PTE present/user/write bits do not
establish effective CPU privileges, PDE rights, TLB invalidation,
hidden segment state, correct fault dispatch or port ownership.
The high alias is also the system VM's V86 mapping; allowing PM
hardware access through it would allow system V86/nested access
unless those paths are independently excluded. Native validation
must settle these questions before allowing a real grant. If the
alias cannot meet the contract, use a separately revocable,
documented mapping strategy rather than global selector surgery.

## VMM boundary

Original assembly, fixed service arguments, no guest-accessible API:

| service (VMM device ID 1) | ordinal | operation |
| --- | --- | --- |
| BuildDescDWORDs | 007A | base, 0xFFFF, data RW/nonpresent, 16-bit byte limit, auto PM DPL |
| Allocate_LDT_Selector | 0078 | actual system VM, high DWORD, low DWORD, count 1, flags 0 |
| GetDescriptor | 007B | selector, actual VM, flags 0; EAX=low, EDX=high |
| SetDescriptor | 007C | selector, actual VM, high DWORD, low DWORD, flags 0 |

See the public [Windows 3.0 DDK Virtual Device Adaptation Guide,
section 19.3](https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/),
[Windows 3.1-era Norton, Writing Windows Device Drivers (1992),
appendix F](https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf)
and [RBIL VMM service inventory](https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html).
The C arguments and DWORD order follow the DDK; the 1992 reference
corroborates the services (its allocation prototype has a duplicated
flags parameter in the searchable text). No donor code or bytes used.
The existing v0250 `_CopyPageTable` and `_ModifyPageBits` boundary is
reused. Read the actual validated VMCB's CB_High_Linear (+4), require
page alignment, >=1 MiB and no 32-bit wrap over the full A0..BF range.

Native runtime qualification is still necessary, especially whether a
nonpresent LDT data descriptor can be allocated after system PM startup,
whether the VMM would modify it, and how system LDT teardown proceeds.
The test does not assume hardcoded DPL 3: VMM chooses application DPL,
C checks nonzero DPL and LDT selector with matching RPL. Descriptor
readback allows the accessed bit to vary, not type, presence, base, size,
limit or privilege. A return of zero, malformed selector, bad descriptor
or mismatched mapping never leads to opening another descriptor.

## Lifetime and ordering

One zero-initialized resident instance per VMM session. Bound to the
exact current system VM generation, real resource registration, shared
registry/producer/map association and independent serialized-scope
callback. No startup allocation before system PM is ready; the startup
stage alone is necessary but not sufficient. Do not expose the selector
to Win16 yet. One allocation attempt; keep selector reserved during the
session, no free/recycling or blind retry. The eventual teardown must
prove all references are gone before recycling/freeing it.

1. EMPTY -> CLOSED: actual system current, producer drained, map
   ready, scope true, existing system high and low A0..AF PTEs denied;
   construct a non-present descriptor and read back allocation.
2. CLOSED -> FENCED: independently certify serialized scope; verify
   closed descriptor then call the actual all-VM V86 fence; verify
   descriptor and exact system high PTE denial again.
3. FENCED -> OPEN: future mapper already installed physical frames,
   logical system physical grant, actual system current, producer
   drained and scope maintained. Check all 16 PTEs in high and current
   low aliases: PFN exactly A0..AF and bits P/U/W all set. Change only
   present in the validated descriptor, read it back, then recheck both
   PTE sets. No physical mapping creation, port grant, producer opening,
   client delivery or scheduler resume in this step.
4. OPEN -> FENCED: close admission and let any active producer leave;
   then validate the open descriptor, clear present, verify; call
   v0250 fence to close all V86 high aliases/current low alias and
   reassert port trapping requests. Verify descriptor and its own
   high PTEs again. Can close from another actual registered VM under
   stable scope; no forced task switch. Reuse same private selector.
5. Failure: retain private instance in FAULT if a descriptor or
   mapping attempt failed; any partial effects require external
   quarantine, not a success reply, rollback or resume. Refusal before
   mutation may leave the old state; caller still owns all route
   and scheduling safety. Do not continue after an uncertain open.
   A closed instance is not sufficient authority to switch hardware.
   In particular, on uncertain descriptor closure do not claim V86
   fence completion; the platform must retain exclusion and terminate
   or implement an explicitly verified recovery.

No native default scope callback, no raw aperture creation, no linkable
production VDD, no DRV/SYSTEM.INI changes. No proof of all other PM
aliases or the effective I/O permission bitmap. A future platform
router must combine those independently, plus page/fault handlers
and lifecycle/message mode, before returning a complete RG fence.
This component intentionally does not change OS-neutral C89 ownership
or Win16 rendering; analogous Windows 95/98 adapters can use a different
native mapping mechanism without changing either.

## Testing and next work

Real VGA/ET4000AX owner/registry/map/cooperative producer host fixture,
mocked VMM descriptors, roster, PTE and scope observations. Tests cover
allocation with denied PTEs, active producer deferral, absent scope,
malformed descriptor / invalid selector, readback, wrong PFN, changed
alias/system generation, missing mapping, failed (partially mutating)
SetDescriptor, V86 readback failure and a second open of the same
selector. Deny open from guest context; close from registered guest
context. Zero physical bus I/O from the aperture module. Strict GAS
translation verifies exact instruction/service bytes, no relocations.
The native build inventory compiles C and assembles shims as separate
staged objects; normal production targets are unchanged.

Next: qualify a private native page grant/physical route for this exact
aperture (including cache/TLB and all aliases, not just the descriptor).
Then connect the resident PM endpoint/driver lease to real render
operations and prove all competing routes, including nested V86.
No native installation/test request for v0253 in isolation. Retain
the working OEM-compatible software driver until a complete isolated
replacement VDD can be exercised; do not resume OEM S3 acceleration
work or add VESA.
