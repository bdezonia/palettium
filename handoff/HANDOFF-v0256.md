# v0256 — native Win16 selector observation

Read docs/v0256-pm-selector.md. Added real CPU-side LAR/LSL/VERR/VERW
and CS privilege check to staged native transport. Exact 64 KiB
USE16 present writable data window, no assumed application ring,
no target selector load/dereference. Failed observation means
uncertain server state; no selector delivery, retry or blind release.
Wire protocol unchanged.

PALPSEL.EXE is a standalone owned-RAM calibration diagnostic;
build via windows/win31/build-pmselector.sh. No native test
requested solely for this overlay. It is not the high-alias
qualification. No production driver, SYSTEM.INI or working OEM
VDD/grabber changes. Native test next should bundle calibration
with the isolated nonvideo high-alias experiment described in
the document. Resolve PM callback, ownership, nested/system V86,
other aliases and lifecycle authority before real display access.
If raw access cannot be defensibly excluded across client return,
prefer bounded synchronous mediated resident access with transient
mapping and batched transfers, not a permanent mapping or global
selector mutation. Retain shared C89 architecture and small boards.

Validation: v0255 full snapshot SHA256 manifest passed before
edits. Final make test-all exit 0, 363 PASS lines including
actual native transport C guard with stand-in assembly, pure
C89 predicate, and exact 16-bit GNU assembly bytes/no relocation.
Native master mock orchestration passes; 172 planned jobs.
GCC freestanding 32-bit syntax/layout with Watcom keyword
stand-ins passes for new selector and native transport C.
No actual Open Watcom build or Win386 native test in this executor.
