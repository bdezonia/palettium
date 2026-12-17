# v0246 — isolated native V86 map and revoke

## Native evidence from v0245

Three verbatim user reports are in handoff/evidence. All had the
v0245 signature, flags 0007, twelve exact byte IN responses, no
unexpected operations. A generation 1 reads 0->4; B generation 2
reads 0->4; A generation 1 reads 4->8. This qualifies the real
native install/enable and scalar I/O callback bridge under that
test, not VGA ownership, arbitrary I/O instructions or scheduling
fences. No additional PALPORT test requested.

## Isolate addresses before testing maps

Use a VMM-allocated global V86 data area (one aligned 4 KiB page),
not a guessed UMA address or a page inside the active video VDD's
A000-BFFF range. VMM returns a linear address, NOT a physical
address. Require page alignment and 10000h..9F000h so the test
fits entirely in conventional V86 address space and the documented
_MapIntoV86 lower bound. An unacceptable allocation is not used.
The reservation remains for the Windows session.

The Microsoft 3.0 DDK describes a page-aligned global V86 area
as a reservation whose actual mappings are local to each VM.
With GVDAReclaim the original page is reclaimed and the NUL page
installed. Mapping before Sys_VM_Init is forbidden; explicit
initial mapping for each guest at Create_VM is recommended.
The 1993 Thielen reference corroborates the 3.1 allocator and
flags; Norton describes the 3.1 MapIntoV86 and CopyPageTable ABI.

Use four small new native shims, each audited:
* 00A8h _Allocate_Global_V86_Data_Area(4096,408h):
  GVDAPageAlign (8) | GVDAReclaim (400h). Device_Init only.
* 006Ah _GetNulPageHandle(), a special handle, not a PFN.
* 005Dh _MapIntoV86(hMem,hVM,V86Page,1,0,0):
  exact one page, no offset/flags, return nonzero on success.
* 0061h _CopyPageTable(linearPage,1,privatePtePointer,0):
  compare a fresh copied entry, never modify a real page table.
  For the current or noncurrent guest, the documented CB_High_Linear
  field at Win3.1 VMCB offset +4 yields the high linear alias.
  Overflow is refused before shifting to page number. No client
  address or arbitrary map command accepted from a DOS program.

The previous PALMEM native _PageAllocate/_PageGetSizeAddr/_PageFree
shims are reused (PG_SYS fixed and zero-initialized), already
qualified in v0237/v0238. No BIOS, framebuffer, VGA port, UMB,
physical page mapping, fault hook, or protected-mode aperture work.

## Lifecycle and safety

Device_Init reserves address and installs private read-only query.
Sys_VM_Init obtains NUL handle, maps only our reserved page into
the system VM and records its present physical frame via a fresh
PTE copy. No private backing ever mapped into the system VM.

At Create_VM, explicitly map and verify NUL in the new guest (even
if the diagnostic has insufficient free records). Allocate one
fixed PG_SYS page for each of two tracked guests; check the lease
using _PageGetSizeAddr, address alignment and system PTE present,
different from NUL. Fill all 4096 bytes with a generation-specific
pattern via the system allocation address. Map at the reserved V86
page number and compare the new high-alias PTE physical frame
against the system allocation. Require present/user/write bits.
Only a verified mapped guest with VM_Init notification gets its
reserved segment and generation from the query.

A mapped guest cannot be retired solely because a termination
notification has occurred. VM_Terminate suppresses readiness;
VM_Not_Executeable replaces its private mapping by the NUL mapping,
requires successful service and verifies the physical frame against
the NUL frame observed at Sys_VM_Init. Only then is lease eligible
for release at Destroy_VM. Abnormal VM_Not_Executeable also
works without a normal VM_Terminate. Count successful verified
revocations and releases independently. If a mapping attempt
fails, conservatively treat it as potentially referenced until
verified NUL remap. Never free a possibly mapped page, including
when Destroy_VM unexpectedly arrives without revoke, or if NUL
mapping/PTE verification fails. Quarantine lease until Windows
session teardown rather than risking use-after-free. No memory
service after shutdown controls. No application blocks, no
physical I/O, no writes by DOS, no reads of NUL page contents
(which are not defined).

Native DOS reader checks Enhanced mode, exact private six-word
query signature/response, flags, bounded aligned returned segment
and live generation. Then compare ALL 4096 bytes of the page with
the expected generation pattern, stopping at first mismatch;
confirm an unchanged report afterwards. No other memory touched
by diagnostic beyond its own normal DOS runtime and the one
reserved test page. PTE proof and actual guest data are distinct
checks. This does not prove arbitrary page revocation or hardware
mappings, raw VRAM state, latch ownership or VGA fault handling.

## One native Enhanced test

Apply v0246 over v0245. Build only:

    sh windows/win31/vxd/build-mapprobe.sh
    sh dos/build-vmm-mapprobe.sh

Use a disposable 86Box snapshot with existing normal VDD, driver
and grabber untouched. Shut down Windows. Copy freshly built
build/vxd/PALMAP.386 to C:\WINDOWS\SYSTEM. Replace previous
experimental PAL*.386 device lines with just:

    device=PALMAP.386

in [386Enh]. Copy the newly built build/dos/PALMAP.EXE into
the DOS utility directory. Start Enhanced mode. Open two
independent DOS sessions A and B (not nested COMMAND.COMs).
Run in A then B:

    PALMAP C:\MAPA.TXT
    PALMAP C:\MAPB.TXT

Both expect 4096/4096, same returned segment, distinct generations
(typically 1/2), flags 0007, revoked=0, freed=0. Close A normally
(type EXIT in A). In B after A closes, run:

    PALMAP C:\MAPB2.TXT

Expected same B generation/segment and all 4096 bytes correct,
revoked=1, freed=1. Destroy_VM may be delayed relative to
VM_Not_Executeable; if B2 has revoked=1 freed=0 report that
rather than forcing termination. If first B report fails,
still return the reports. Do not manually inspect/write returned
segment or run on real hardware. Remove experimental device line
when finished and restart. Snapshot rollback on boot/runtime
failure. If pack rejects actual Watcom link, preserve build/vxd/
PALMPRAW.386 and build output; do not install raw. No repeat on
other graphics chipsets or Standard mode needed.

Native service wrappers are new and not yet executed or linked
in the host executor. The host mocks verify policy/lease failure
branches and actual reader bounds and post-read state; separate
LE fixture tests audit new shims and reject corrupted native
encodings. They cannot substitute for actual Windows results.

## Next boundary

After this candidate passes, investigate VDD's native page
assignment, exclusive VGA resource ownership and scheduler/producer
fences. Global V86 page reservation in this probe is NOT the same
as assigning device aperture pages via Assign_Device_V86_Pages.
Do not hook existing OEM VGA aperture/ports. No physical video
mapping or replacement VDD until those contracts are explicit.
Keep shared C89 video state, mapping and save/restore architecture;
this is a narrow Win386 qualification diagnostic, not a new
chipset-specific API.

## Period interface references (facts, no reused sample code)

- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide,
  sections 19.4, 19.6 and 19.10; aligned global V86 reservation,
  local map lifetime and high-linear page table copy:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Thielen, Writing Windows Virtual Device Drivers (1993),
  pp. 180–182, Allocate_Global_V86_Data_Area:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Norton, Writing Windows Device Drivers (1992), pp. 126,
  279, 326–328, 334; VMCB and mapping service contracts:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Schulman, Dr. Dobb's Journal Jan 1994, Figure 4, Win3.1
  VMCB offsets (CB_High_Linear +4):
  https://jacobfilipp.com/DrDobbs/articles/DDJ/1994/9401/9401l/9401l.htm
- RBIL VMM service ordinals, corroborated by period references:
  https://www.delorie.com/djgpp/doc/rbinter/it/65/12.html
