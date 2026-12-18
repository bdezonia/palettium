# v0269 — isolated native V86 byte retirement probe (PALRET)

## Why this is not an extension of PALMAP

Thielen, _Writing Windows Virtual Device Drivers_ (1993), printed p. 42,
https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf#page=61,
specifically prohibits hooking or changing page protection on a V86 range
returned by _Allocate_Global_V86_Data_Area. PALMAP's reclaimed global RAM
page therefore cannot be reused for this experiment. Pages assigned with
_Assign_Device_V86_Pages can be hooked; already-claimed pages and normal
conventional V86 RAM are unavailable for this technique. See also
pp. 36–38 of that reference and the Win3.1 callback/frame evidence in
docs/v0268-v86-byte-completion.md.

PALRET is a separate opt-in VxD and DOS executable. It uses exactly
one candidate non-video V86 page D0h (D0000h–D0FFFh) as a deliberately
unused diagnostic address, **not** as physical RAM. No port I/O,
physical/MMIO writes, GPU probing, or change to the installed display
driver. It never maps physical D0000h into a guest. Its fallback is
one allocated, fixed, supervisor-verified PG_SYS RAM page, not the
D0000h physical address. It does not allocate in the fault callback.

This page is not inferred to be free just because it is D0000h.
Operator must use a disposable emulated machine with no ROM, EMS
page frame, UMB, RAM adapter, or memory-mapped device there; disable
EMM386 and other upper-memory managers in that snapshot, and exclude
the 4 KiB range in Windows. The probe checks the actual VMM global
and system-VM claim bit and original low PTE before assignment;
present writable or foreign-frame pages refuse. It permits an
absent mapping or a read-only identity entry **only in this explicitly
controlled test configuration**. No scanning for other candidate pages
or fallback to real video/ROM. A conflict or unsupported service is
a result to report, not permission to force the reservation.

For historical config context, Microsoft KB Q82711 explains the
relationship of EMM386 exclusions and Windows EMMExclude:
https://techshelps.github.io/MSDN/KB/Source/win3x/q82711.htm .
A Windows exclusion is not proof that an actual device or ROM is absent.

## Native experiment

- Sys_Critical_Init: check exact current notification VM, both VMM
  page-claim masks and safe candidate PTE; assign fixed D0h; verify
  global bit. Device_Init: checked system VM, install fixed page hook
  and the private INT 2F chain. Failed partial registration vetoes init.
  No direct access to physical VGA or arbitrary pages.
- Only first non-system VM lifetime is eligible. Create_VM allocates
  one private fixed page, verifies size/linear address/supervisor PTE
  and PFN, initializes its one fallback byte at 21h to 39h.
  VM_Init makes the test eligible. No guest code runs from the
  diagnostic D0h page.
- PALRET.EXE uses a query then executes a large-model assembly routine.
  The ARM request carries a CS:offset of its exact 13 code bytes;
  the actual INT2F EBP must equal the current VMCB client pointer at +8.
  Candidate saved CS must agree. Stable VMCB high alias +4, aligned
  supervisor-writable candidate frame extent, code low/high PTE
  identity with present user access, non-VGA/non-ROM PFN, exact
  instruction bytes, all within one conventional-memory page below
  A0000h, are mandatory. Neither a guest-supplied flat pointer nor
  page-hook EBP is trusted. Only after these checks is the private
  fallback page mapped and independently checked, then the one guest
  target page closed with _ModifyPageBits(PG_HOOKED). Both current
  aliases must have all three access bits clear.
- ARM returns success only after those checks. The DOS assembler
  sets ES=D000h, AX=127Bh, DX=1234h, then executes:

      26 C6 06 21 00 5A    MOV byte ES:[0021h],5Ah
      42                   INC DX
      26 8A 26 21 00       MOV AH,ES:[0021h]
      42                   INC DX

  Only those two known access events may retire. Each callback sees
  page number D0h, actual VM and exact client CS:IP, ES and AX/DX
  sentinels. It rechecks stable code/alias/frame proof and uses the
  v0268 common decoder. The test write updates only a VxD-private
  byte, never the fallback page; test read returns that byte into AH.
  Return with saved IP advanced and all other client fields unchanged
  except AX on the read and RF when hardware restart semantics demand.
  Verify changed and untouched fields by rereading the actual frame
  before returning from the callback. Both target aliases remain
  closed through both successful retirements. Exact two faults/two
  retirements, DX:AX=1236:5A7B and fallback byte still 39h are required
  before report PASS. If the instruction simply retried on a direct
  mapping, it cannot satisfy all these conditions.

## RF and refusals

Intel _80386 Programmer's Reference Manual_, section 12.3.1.1:
https://pdos.csail.mit.edu/6.828/2017/readings/i386/s12_03.htm .
Hardware fault entry may save RF=1 and successful ordinary MOV
completion clears RF. This probe records both original 32-bit flags,
uses the normalized RF-cleared snapshot for the shared strict decoder,
and explicitly clears only RF on the native saved flags upon successful
retirement if it was present. The generic v0268 decoder still refuses
RF; no production behavior changes. No debugger, watches, breakpoints,
single-step, or interrupt-shadow conditions permitted for the controlled
assembly sequence. TF remains refused and raw flags are reported.
A known but unconsumed MOV refused by the decoder may retry on the
owned fallback page, setting explicit REFUSED; it cannot pass.
Unexpected page/VM/event, code mismatch or partial publication is
terminal (Fatal_Error_Handler), not a retry on an arbitrary mapping.
In particular, a second callback for an already consumed instruction
cannot be counted as success. An unsuccessful ARM never authorizes
the DOS routine to touch the diagnostic segment.

Finish restores the owned fallback mapping and verifies both aliases
before declaring completion. At VM_Not_Executeable the VxD remaps the
system NUL page only for the stopped guest, verifies the private PFN
is gone (both aliases when current), and frees the owned block at
Destroy_VM only after verified removal. On late failure retain the
block until session exit. No second guest can arm in the same boot.
No production VDD or other VxD probe should be loaded together with
this experiment.

## Build and run (one controlled 86Box Enhanced test)

From repository root after applying v0269, with Open Watcom configured:

    sh windows/win31/vxd/build-retprobe.sh
    sh dos/build-vmm-retprobe.sh

The native-all/check-all matrix also includes both recipes. Output:
`build/vxd/PALRET.386` and `build/dos/PALRET.EXE`. The former must
pass the existing resident LE packer with its new retirement profile,
including exact wrapper/service encodings, callback target, state
relocations and terminal disposition. If build or pack fails, preserve
the error and (if available) build/vxd/PALRTRAW.386; do not install the
raw file. No actual Watcom execution in the development workspace.

1. Snapshot a disposable Windows 3.1 386 Enhanced 86Box VM. Keep
   working OEM-compatible display/VDD configuration. No other
   Palettium .386 diagnostics. Verify no device ROM, UMB or EMS page
   frame occupies D0000h–D0FFFh; do not try on bare metal. Disable
   EMM386 and other upper-memory managers for this test, leaving
   ordinary HIMEM.SYS if needed. Do not run a memory scanner or debugger.
2. Copy PALRET.386 into C:\WINDOWS\SYSTEM and PALRET.EXE to the
   directory used for DOS tests. Back up SYSTEM.INI. In [386Enh],
   add (merge the exclusion with any existing EMMExclude list,
   rather than dropping other exclusions):

       EMMExclude=D000-D0FF
       device=C:\WINDOWS\SYSTEM\PALRET.386

   This exclusion is not a direct grant; the probe still checks the
   VMM reservation. If the candidate refuses, send the report; do
   not use another page or force assignment. If Windows fails to
   boot or the test stops the VM, restore the snapshot/remove the
   diagnostic entry from DOS. This is an isolated bring-up probe,
   not a generally installable VxD.
3. Boot Enhanced mode and start a single fresh MS-DOS Prompt. Do not
   start other DOS boxes first. Run PALRET.EXE exactly once; it exits
   automatically and writes PALRET.TXT (flushes the Before header).
   Send the complete file, even if refusal or failure. Expected PASS
   reports state=3, reason=0, retired=2, faults=2, Client DX:AX=12365A7B,
   and both raw original flags. If it stops/hangs, do not keep retrying;
   report what happened and restore snapshot. One controlled test is
   sufficient; no Standard mode or other chipset repeat.
4. Close the DOS box, exit Windows, remove PALRET device entry and
   temporary exclusion or restore snapshot.

## What this checkpoint proves

Host mocks exercise exact native-shaped frame bytes/offsets and
register publication, RF clear and TF refusal, alias mismatch, code
mismatch, wrong VM/page/event, reservation and close refusal, failed
publication (no retry), and failed revoke (no free). Independent LE
fixtures exercise exact service and callback bytes and corruptions.
DOS reporter mocks check strict result/counters/registers, no test
execution on unavailable/wrong mode/version, and full flags.
Actual native ABI, target page availability, Watcom encoding/link and
VM runtime are **unverified until the requested native run**.

Next on native PASS: use the qualified client-frame/fetch/publication
boundary for exact private and live physical-owner single-event byte
completion and preserve latch/scratch provenance on the live owner.
If refused, first inspect the concrete reason/flags and actual
page/client state; do not bypass the checks or add a board-specific
workaround. Native production page route remains DIRECT only.
