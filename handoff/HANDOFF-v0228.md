# v0228 — observable native lifecycle bridge

Read docs/v0228-native-lifecycle-probe.md. Incremental atop v0227.
v0227 PALPROBE/PALSYSVM native Watcom builds and audits passed.
User confirmed active SYSTEM.INI/file and missing-name boot refusal.
Windows startup succeeded with PALSYSVM; uploaded BOOTLOG lacks all
VxD records. Preserve evidence; no direct proof of control callbacks.

PALLIFE independent optional .386 uses four-DWORD resident diagnostic
state, observes Device_Init (public system handle query), Init_Complete,
Sys_VM_Init, guest Create_VM, VM_Critical_Init, VM_Init. Exact qualified
sequence yields a single ordinary SHELL_Message via public service.
No callback, fallback, private ID, video hardware, port/page hooks,
mapping, allocation or display changes. No message is inconclusive.
Only Device_Init can fail via CF. Actual VMM data/C ABI and message
availability pending native test. No test of real video registry.

LE audit validates resident objects/DDB, initialized zeros, control
entry relocation, native bridge instruction shape and local message
pointer; two relocation operands and compiled C body not audited.
Existing probes unchanged. One native Enhanced boot with PALLIFE
alone, one DOS prompt, note whether message appears, clean exit.
Keep current VDD/grabber and display; no S3 OEM acceleration debug.

Next: record result; qualify native resident lifecycle bridge and
integrate shared registry in isolated non-hardware diagnostic, then
public VMM serialization/clock and real mapping/hook failure policy.

Validation: full test-all exit zero (288 PASS); final focused C89
and 9 Python checks passed (new stale-output guard added after the
full run), ASan/UBSan passed with leak detection disabled.
Host GNU assembler cross-check of the wrapper encoding passed;
not a native Watcom build or VMM execution. Native v0228 pending.
