# v0123 — Win16 diagnostic code segment

Apply over v0122. Native Watcom link failed with E2021: `_TEXT` exceeds
64 KiB by 866 bytes (66,402 bytes total). The compact model (-mc) uses
near code calls and far data pointers; the entire default code segment
cannot grow beyond 65,536 bytes. Merely adding source files would not fix
this, nor would turning OpTrace off at runtime.

Keep -mc, the shared renderer, native DDI and assembly hook ABI, and
existing KERNEL-only boottrace interface. Move the profiler, trace-word
formatter, cursor snapshot reporting and cursor history dump to a named
`PALDIAG_TEXT` code segment with Watcom `code_seg` pragmas. Calls crossing
segment boundaries explicitly use `__far`. Two far logging bridges and
far target classification remain in the default segment. No near call to
the core is intended from the new segment. Restore the default segment
after every block. The existing unified link recipe marks all code fixed
and preloaded and retains the NE import/residency/export audits. No
changes to profiler semantics, shared drawing or cursor compositing.

Host tests exercise the same code with the Watcom-only placement and far
qualifiers disabled. Native Watcom is unavailable in the patch environment;
actual segment layout, generated calls, headroom and runtime are pending.
See Open Watcom C/C++ User's Guide, 16-bit CODE_SEG pragma and Code Models:
https://open-watcom.github.io/open-watcom-v2-wikidocs/cguide.html

Build using the standard complete script. If it links, save
`tests/exes/PALWIN31.map` for code-segment headroom review. If it fails,
report the complete linker diagnostic before installing anything. Do not
change -mc to -ml without auditing the renderer callbacks and assembly ABI.
On successful link/audits, continue the v0122 paired Enhanced-only
operation-trace test. v0121 remains the native working fallback.
