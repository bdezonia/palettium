# v0229 — explicit native lifecycle report

## Why change the diagnostic?

v0228 built with Open Watcom and passed the static LE audit. The
maintainer opened a DOS prompt under Windows but saw no message box.
A missing SHELL message is inconclusive: it cannot distinguish the
lifecycle gate, its wrapper or the notification delivery path.
Do not retry the popup or change the display driver. Query the
resident state explicitly instead.

## Scope and architecture

PALQUERY.386 is a separate opt-in diagnostic, using the original
portable lifecycle predicate from PALLIFE. It retains a 16-message
bitmap, a sticky qualified-sequence bit and an installation-request
bit in addition to the four-DWORD lifecycle record. All control
messages 00h–0Fh are recorded even when the sequence gate rejects them.
Stage 4 is terminal, not by itself evidence of success. The sticky
qualified bit specifically records the successful VM_Init sequence.

At Device_Init only, validate EBX against Get_Sys_VM_Handle and then
install one public VMM Hook_V86_Int_Chain hook for INT 2Fh (EAX=2Fh,
ESI=resident handler). If installation fails, return CF set. After
successful installation there is no later failure/unload request;
the callback remains resident until Enhanced Windows shuts down.
This is a software multiplex interrupt, NOT a video, port or page
hook. No VDD registration, resource allocation, private device ID,
exported API/service table, access to video hardware or guest pointers.
No SHELL calls. No file I/O in Ring 0.

The hook uses the incoming EBX (current VM) and EBP (client frame);
it preserves native registers and flags except CF. It chains unrelated
requests with CF set and consumes only the exact six-word test signature
with CF clear. It changes only six client register low words; upper
words, client flags, EBP, and other client fields are untouched.
The callback and C89 state are resident. The six-word signature is
an experimental local convention, NOT a registered multiplex ID;
only install in a disposable development VM.

| Register | Query | Reply |
| --- | --- | --- |
| AX | E7A9h | 504Ch |
| BX | 5041h | 0229h (protocol version) |
| CX | 4C56h | bitmap of messages 00h–0Fh |
| DX | 4D4Dh | bit 0 system validated; bit 1 qualified; bit 2 current guest matches |
| SI | 0229h | lifecycle stage (0–4) |
| DI | A55Ah | guest stage (0–2) |

PALVMM.EXE uses DOS INT 2Fh AX=1600h first to check for Windows
3.1x Enhanced mode, then issues the diagnostic request only in that
environment. It creates/replaces PALVMM.TXT in the current directory,
showing detection result, raw registers, decoded flags and every seen
message. It prints a short console summary after writing the file.
A valid reply proves the native query bridge ran; a qualified
sequence also requires the six expected notification bits (038Eh)
and the two relevant flags. A different current VM does not invalidate
the evidence of an earlier completed sequence. No reply is inconclusive,
not proof of failure to load.

The LE audit checks the DDB, all resident objects, zero-initialized
state, the control pointer fixup, both wrappers, public service
ordinals, relative hook callback address, carry paths and stack
cleanup. The state address and external C call operands are not
audited, and compiled C execution still requires native validation.

## One native Enhanced test

From the repository root:

    sh windows/win31/vxd/build-queryprobe.sh
    sh dos/build-vmm-query.sh

The first should print a static audit PASS; the second should build
build/dos/PALVMM.EXE. If either fails, send the build output; do not
use stale binaries. The obsolete CONST class directive was removed
from PALLIFE.LNK (the previous warning is not a runtime diagnosis).

Snapshot the known-working ET4000AX VM. Exit Windows and remove the
previous Palettium experimental device= line (PALLIFE/PALSYSVM/PALPROBE
if present), preserving the rest of SYSTEM.INI. Copy PALQUERY.386 from
build/vxd into C:\WINDOWS\SYSTEM, copy PALVMM.EXE to C:\, and add to
the existing [386Enh]:

    device=C:\WINDOWS\SYSTEM\PALQUERY.386

Boot Windows Enhanced, open a DOS prompt, and enter:

    C:
    CD \
    PALVMM.EXE
    TYPE PALVMM.TXT

Send C:\PALVMM.TXT regardless of PASS/incomplete/no response, and
note if Windows exits normally. There is intentionally no popup.
Close DOS, exit Windows, restore the previous SYSTEM.INI (remove
the experimental device line). A startup failure is also useful
evidence; restore the snapshot or INI. No display driver rebuild,
Standard-mode test or S3 acceleration experiment.

## Interface reference and limits

Public Windows 3.0 DDK Virtual Device Adaptation Guide, VMM services,
Hook_V86_Int_Chain and client register structure:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
(Public interface reference; Windows 3.1 qualification still required.)
RBIL VMM device ID/service ordinal table:
https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html

The VMM service uses a 32-bit client frame prefix with EDI/ESI/EBP/
reserved/EBX/EDX/ECX/EAX at offsets 0/4/8/12/16/20/24/28.
Native placement and sizes have compile-time checks. Host tests use
widened unsigned long and check low-word semantics. This is diagnostic
code, not the production video ownership API. Integrate shared VM
registry only after the actual native ABI is qualified.
