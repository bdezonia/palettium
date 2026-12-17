# v0253 — private system-VM PM aperture

Continue v0252. Original Win386 LDT wrappers: BuildDescDWORDs,
Allocate_LDT_Selector, GetDescriptor, SetDescriptor, actual
CB_High_Linear. One private nonpresent selector per session,
64 KiB byte-limit A0000 high alias, automatic application DPL.
No shared KERNEL __A000H mutation, no additional physical alias.
Allocation/descriptor/readback, conditional open only after
actual modeled physical PTEs + system ownership, descriptor-first
closure followed by v0250 all-VM V86 fence. Producer drain and
exact generation + externally verified scope remain mandatory.
No selector delivered to clients, no in-session free/recycle.
Failure is quarantine, not automatic recovery; no full RG fence
claim. No native raw mapping implementation or production link.

See docs/v0253-vdd-aperture.md for service ABI and limitations.
High alias also used by system V86; native effective PM access,
PDEs, TLB, nested execution/other aliases and port ownership
remain unproved. Nonpresent descriptor allocation is candidate
until tested on Win386. Do not add permanent extra PM alias
or assume descriptor invalidation revokes cached segments.
Next: qualify actual bounded revocable page grant, complete
scope and routes, connect native PM endpoint/DRV lease and
startup/shutdown, then batch tests together. No S3 OEM debugging
or VESA. No native installation/test requested for this overlay.

Native master plan 168 staged jobs; no Watcom/Win386 in this
environment. Existing drivers and SYSTEM.INI unchanged.

Validation: make test-all exit 0, 360 PASS lines, including both
VGA/ET4000AX aperture fixtures and five exact-byte native shims.
Focused final-source test also exit 0; GCC freestanding 32-bit
C89 syntax/layout with Watcom keyword and limits.h stand-ins
passes. Mock native master regression passes. These are not
native descriptor/page permission or actual Watcom tests.
