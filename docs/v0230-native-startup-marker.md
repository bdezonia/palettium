# v0230 — isolate Device_Init from SHELL and interrupt dispatch

## Native evidence

The maintainer's v0229 DOS report confirms Enhanced Windows 3.1
(AX=0A03h on INT 2Fh AX=1600h), but all six query words were
returned unchanged. No response does not determine whether the
control procedure ran, the hook was installed, or the dispatch
reached the qualifying signature.

We obtained and independently inspected the actual Watcom-linked
PALQUERY.386, SHA256 d625a1c8f087ee6a02a0174f4f650f98df2a27226f31a76ddd96e84504c15278.
The binary contains correct resident object flags, DDB export and
control relocation, both state-address fixups, cdecl call targets,
relative hook address, service ordinals, and flag/stack handling;
the C body checks the intended client offsets. See
handoff/evidence/v0229-native-binary-audit.txt and v0229-PALVMM.TXT.
This is stronger static evidence than the original audit alone,
but does not establish execution in the guest. The submitted
binary is not included in the patch.

## New independent probe (intentionally stops startup)

PALMARK.386 is standalone and assembly-only, with no C state,
file IO, private ID, API, SHELL calls, V86 hook, port/page hook,
display access or mode ownership. It is deliberately NOT a driver
for normal use and NOT a replacement for PALQUERY.

All control messages other than Device_Init return normally with
carry clear. Device_Init saves the incoming EBX and calls the
documented VMM Get_Sys_VM_Handle (service 00010003h). It compares
the returned nonzero handle against the incoming EBX. It selects
one of two inline resident null-terminated text markers, then calls
Fatal_Error_Handler (service 000100BEh) with ESI pointing to the
marker and EAX=0 (orderly return to real mode, no hang flag).
This public service is documented not to return. The defensive
return path only handles an unexpected return from that service.

The goal is a visible DOS startup-stop marker, not a successful
Windows session. There is no DOS window to obscure it. This tests
the Device_Init dispatch and direct VMM call bridge without the
other observed notification paths. The LE audit checks all wrapper
instructions/branches, local text bytes and pointer displacements;
no compiled C or external call/state operands are present. The DDB
control pointer is the sole permitted loader relocation.

References (public interface, not copied code):
- Windows 3.0 DDK Virtual Device Adaptation Guide, Chapter 32,
  Fatal_Error_Handler: https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
  Specifies ESI message pointer, EAX exit flags with zero for no hang,
  notification of initialized devices before real-mode return.
- RBIL VMM service table (0003h Get system VM, 00BEh fatal handler):
  https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html
- Norton, Writing Windows Device Drivers (1992), Chapter 7,
  Device_Init EBX contains system VM handle:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf

## One controlled native boot on a disposable snapshot

    sh windows/win31/vxd/build-markprobe.sh

Expected static PASS and build/vxd/PALMARK.386. Do not use stale
output if build fails. Before testing, close Windows, snapshot the
working ET4000AX VM and back up SYSTEM.INI. Remove the PALQUERY
device line, leaving the OEM VDD/grabber/display unchanged.
Copy PALMARK.386 into C:\WINDOWS\SYSTEM and set the only
experimental VxD line under [386Enh]:

    device=C:\WINDOWS\SYSTEM\PALMARK.386

From real DOS, start Windows with WIN /3. It is expected to STOP
startup and return to DOS, not open Program Manager. Report exact
marker if shown:

    PALMARK v0230: system VM match
    PALMARK v0230: system VM mismatch

Either marker proves Device_Init reached and direct native service
calls execute. A mismatch isolates the equality gate. If Windows
starts normally, the marker did not become observable; a generic
error or hang without our text is likewise not proof of the
comparison. Report what actually happened. Do not keep retrying.
Remove PALMARK from SYSTEM.INI before starting Windows again,
or restore the snapshot. No PALVMM.EXE run or other test required.

Do not resume S3 OEM acceleration work. Native VDD replacement
remains pending reliable VMM dispatch/qualification.
