# v0227 — first public VMM service boundary

Incremental atop v0226. Read docs/v0227-native-system-vm.md.
PALPROBE stays an inert loader-only control. New PALSYSVM.386 includes
only a Device_Init-gated Get_Sys_VM_Handle call via public VMM service
encoding, followed by a pure C89 exact nonzero comparison of queried
and incoming handles. No pointer dereference, no persistent data,
no hooks, hardware, memory grants or installed VDD replacement.
LE check verifies DDB, loader control relocation, resident code
objects, exact gated service site, stack cleanup and CF return paths.
The checker and audit fixtures are not proof of native call relocation.

Native Watcom tools and Windows VM absent here. Ask maintainer for
one Enhanced test using PALSYSVM alone, build output and fresh BOOTLOG.
If it fails, PALPROBE is the separate loader-only isolation control.
Existing valid display driver and OEM VDD/grabber remain unchanged.
Do not install the two probes together or change S3 settings other
than retaining acceleration off.

Hook rollback: public multi-I/O hook failure identifies failing port
but does not promise all-or-nothing installation. Do not return
ordinary init failure after publishing live callbacks until removal
or loader cleanup is verified. Native abort or retained resident
fault path must be designed before real hooks. No hooks yet.

Next after evidence: qualify resident data/VM lifecycle control
bridge (system bootstrap, guest creation and explicit shutdown)
and VMM clock/serialization service boundary. Continue core reuse;
no S3 OEM VDD acceleration debugging, no VESA.

Validation: full test-all exit zero (287 PASS lines), final strict
C89 host comparison and seven Python tests passed (including
wrapper mutation and alternate encodings), ASan/UBSan passed with
leak detection disabled. Final focused rerun followed a conditional
range guard adjustment avoiding always-false native DWORD compares.
Optional GCC -m32 compile could not find multilib system headers;
no native toolchain or runtime validation is claimed.
