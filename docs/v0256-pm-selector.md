# v0256 — CPU-side selector qualification and native route assessment

Continue v0255. The staged private PM transport no longer regards
a structurally plausible LDT selector in a successful ENTER reply
as sufficient even for local admission. Native Win16 code makes
a real processor observation before passing that reply to the
client. This is a **necessary descriptor check**, not an aperture
grant, native scheduler proof, or substitute for a memory test.

## Concrete native check

New original USE16 assembly palps16.asm observes the candidate
selector using LAR (32-bit destination), LSL (effective inclusive
limit), VERR and VERW, recording each instruction's ZF independently
and CS&3 (actual CPL). It never loads the candidate into a segment
register, accesses memory through it, changes a descriptor, calls
Windows/DPMI/VMM, disables interrupts, or touches physical ports.
Only the caller's local result buffer is written. Full GPRs,
flags and ES are restored. Failed LAR/LSL outputs are zeroed.
The C89 validator requires all four successful observations, a
nonzero actual application CPL, matching selector RPL/DPL/CPL,
nonzero LDT index, exact FFFFh inclusive limit, present normal
expand-up writable data, USE16 and byte granularity. The accessed
bit and architecturally undefined LAR result bits are ignored.
LAR/LSL alone do not guarantee presence; the access byte is
checked explicitly. No hardcoded ring 3.

Native pal_pm_native_exchange applies this only to an identifiable
successful ENTER response, after the far call and before returning
success to the generic client. HELLO/LEAVE and wire format unchanged.
On a failed observation the transport reports uncertainty:
the server may really have an active token/mapping. The client
faults without exposing the selector; do not blindly send LEAVE,
retry ENTER, call USER/GDI, or continue normal operation. The
independent driver must eventually implement terminal disposition.
This is the existing fail-closed transport contract. No positive
native authority callback supplied.

LAR cannot report base, actual page-table permissions or stale
cached segment state. The VMM-side exact descriptor and PTE
audits remain mandatory; the CPU-side check cannot replace them.
Do not use this routine on V86 or a 286. Its successful outcome
does not prove any address can be accessed.

## Native calibration executable (new, no video)

PALPSEL.EXE tests actual CPU instructions in Win16 application
context and a Windows-owned, locked 64 KiB RAM block. It allocates
a private alias of that block, bounds the alias to FFFFh and
compares its base with the original block. With the CPU check
passed, verify every byte both directions using distinct patterns
through original and alias descriptors. Narrow ONLY the private
alias to 0FFFh and inspect (never dereference beyond the new
limit). Null selector test exercises negative observation;
the 4 KiB alias exercises limit rejection. Both selectors are
application resources, no global KERNEL selector mutation.
On alias free failure do not explicitly free its referenced block.
No replacement VDD, no experimental SYSTEM.INI line required.
C:\PALPSEL.TXT logs CPU flags, actual CPL, LAR and LSL and
data access outcomes. Build with:
    sh windows/win31/build-pmselector.sh
Runtime optional later as part of the bundled high-alias trial,
not a user test request for application of this overlay alone.
A PASS certifies ordinary owned RAM only, NOT VMM high aliases.

## Native route decision and next isolated experiment

The VMM documentation explicitly assigns LDT selector RPL from
descriptor DPL, and BuildDescDWORDs can choose the application
privilege. This corroborates palvap.asm's EAX selector (EDX is
LDT metadata) and v0253's no-hardcoded-ring direction. By
contrast _PageCheckLinRange validates range suitability for
mapping/locking, not effective CPU access; PTE copying does not
establish the parent PDE or TLB permissions. _MapPhysToLinear
is a session-lifetime mapping and is not a revocable PM grant.
There is no documented PM interrupt-chain hook equivalent to
Hook_V86_Int_Chain in the studied DDK; use actual documented PM
API or a deliberately allocated PM callback, not an invented
PM hook or a claimed vendor device ID.

The existing raw PM grant is **still a candidate**, not the
default native access strategy. Establish the missing evidence
without installing a replacement display VDD:

1. Make a separate isolated LE probe using the already accepted
   PALMAP reservation/owned backing pattern and PALMEM fixed
   pages (do not rerun those tests). Reserve only VMM-chosen
   nonvideo conventional V86 space; use one 4 KiB page, bound
   descriptor exactly to it. For this probe, build/test the
   4 KiB variant of the CPU check with the limit explicitly
   supplied by the trusted diagnostic, leaving production
   FFFFh check fixed. Verify allocation address, current and
   system VM, high and low exact backing-frame PTEs and actual
   descriptor base. Allocate a PM callback via documented VMM
   service (private discovery through exact nonvideo query,
   then direct PM entry; qualify return/frame semantics first).
   No unregistered VDD ID, OEM hook or guessing an entry.
2. In actual Win16 PM client use the v0256 CPU observer, then
   a read/write sentinel test of just that owned page from a
   valid selector; confirm both directions through resident
   allocation and again from PM. Compare exact mapped frame
   and pattern separately. A PM failure is diagnostic, not a
   reason to attempt access through an unknown selector.
   Snapshot/rollback if genuine page access unexpectedly faults.
3. Close descriptor, replace page with known private/NUL
   mapping and verify readback. Never intentionally touch a
   revoked physical/unknown page. For an isolated TLB experiment
   remap between TWO owned live pages with distinguishable
   contents and verify the client actually sees the second
   frame; leave both retained until verified cleanup. Do not
   deliberately load a nonpresent selector or read a stale
   selector into freed RAM. Determine observed fault-routing
   behavior separately, with an exact probe-owned access
   instruction and known owned test region, not global #PF
   swallowing.
4. During the experiment explicitly close the reserved page
   for new VMs in Create_VM, before executable state; observe
   system nested V86 alias and any inherited mappings. An
   ordinary PM selector on a VM's V86 high alias does not
   exclude nested BIOS/V86 or unrelated selectors. PM memory
   qualification cannot establish exclusivity.

If the raw path fails, or no defensible exclusion across the
Win16-return interval can be found, choose a **mediated** native
route instead: keep cooperating DRV operations in private RAM
and perform bounded physical transfers/bank/palette operations
inside one synchronous resident callback. Prefer a transient
fixed A000 mapping used by resident code only, revoked before
return to any client, provided the actual VMM/IRQ/VM exclusion
and effective access are qualified for the entire callback.
This removes the need for a driver-visible raw selector/live
mapping spanning arbitrary client execution. It does not by
itself prove scheduler/IRQ exclusion in the callback. It must
not use a permanent physical mapping, arbitrary caller address,
unvalidated buffer or global __A000H modification. The same
C89 renderer and hardware interfaces remain useful; choose
operation/bank/span batching, not a VxD call per pixel. Decide
the concrete buffer and mapping protocol only after isolated
PM/callback qualification, so there is no speculative second
wire protocol or one-board workaround.

## Physical port, page and lifecycle completion boundaries

- Keep global/local trap requests separate from effective
  native PM I/O coverage (IOPL/bitmap/callback reality).
  Use existing exact resource inventory and actual hardware
  backend; a physical owner trap still needs real callback and
  board authority. Do not use Simulate_IO as a physical bypass
  (it routes virtual I/O), or disable all trapping per owner.
  A resident direct scalar access may proceed only for a
  qualified port/width, exact owner and actual compatible
  mode/operation with hidden-state accounting. Word output
  requires qualification of both ports and bus semantics.
- Hook_V86_Page reports page and VM, not the fault's precise
  address, instruction, direction or full PM access context.
  Physical fault resolution must establish actual required
  mapping, exact frame, relevant VGA decode and owning VM
  before returning handled. A nonowner cannot get raw VRAM.
  Guest-private VGA latch/ALU reads/writes require properly
  decoded instruction byte(s) with architectural completion;
  simply mapping a linear shadow is insufficient in general.
  Unsupported or ambiguous fault must not retry the faulting
  instruction indefinitely or claim completion. PM high-alias
  fault delivery must be separately qualified.
- System VM nested V86 execution can occur even while the
  outer PM client is logically active (VMM nested-execution
  services), so producer/token checks alone cannot exclude
  alternate routes. No blanket system VM suspension, no
  long interrupt masking, no critical section claim treated
  as universal scheduler lock. Distinguish voluntary focus
  from mandatory lifecycle and message-mode. New VM creation
  must be fenced before VM execution; pending selection does
  not authorize inherited physical mappings. No new router
  reports fictitious success.

Period references (interface facts, not implementation code):
- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide,
  chapters 19, 20, 21, 22, 28, 29:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Norton, Writing Windows Device Drivers (1992), pp. 135-136,
  281, 285, 335, 355:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Thielen/Woodruff, Writing Windows Virtual Device Drivers
  (1993), chapters 3 and 5:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Microsoft Windows 3.1 SDK Programmer's Reference vol. 1,
  p.118, Win16 selector services:
  https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Microsoft_Windows_3.1_SDK_1992/PC28915-0492_Programmers_Reference_Volume_1_199204.pdf

No new native hardware permission, actual high-alias experiment,
real physical port/fault handler, production VDD or DDI integration
has been completed in v0256. Host predicate tests and exact GNU
as byte audit exercise source/assembly, not native Win386.
