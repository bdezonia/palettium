# v0096: Enhanced cursor mailbox isolation

v0095 runtime mode 0 (PALBOOT 20261129-234239) hangs with cursor
 timer on, batching off, and no hook or repaint integration. Standard
 mode had passed Calculator and Clock window-control tests; Enhanced
 mode failed them. Hang tracing had suppressed one reproduction.

The original Win16 mailbox uses the DDK-style PUSHF/CLI and IRET
trampoline for publishing and consuming mouse coordinates. This patch
adds an optional 386-only latest-position mailbox using single 32-bit
load/store instructions on the X/Y pair, without interrupt masking or
ready-bit acknowledgement. Repeated samples of the same location do
not redraw a visible stationary cursor. EAX is preserved in full; the
rest of the binary remains 286-compatible. This experiment assumes
single-CPU 386 execution and the unified driver's fixed/preloaded data.
It is not a general multiprocessor atomic primitive. Only the unified
Enhanced route may select it; the original code remains the default.

In the existing [Palettium] section keep the authorization keys and set:

    RenderTrace=0
    HangTrace=0
    CursorTimer=1
    CursorScanBatch=0
    EnhancedRuntime=0
    CursorMailbox386=1

Use PALWIN31.DRV. Do not run DOS prompts at EnhancedRuntime=0. Test the
same Calculator or Clock window-control operation. The startup marker
is CURSOR MAILBOX 386. CursorMailbox386=0 reverts the original mailbox
without recompilation. Standard mode always uses the legacy path.

Host tests model latest-position semantics, no-change sampling, queued
moves, scan batching, signed coordinates, and mode gating. Raw opcode
disassembly checks the intended 16-bit instruction stream, not actual
Watcom code generation or Windows interrupt safety. Native build and
runtime validation are pending. A successful run would implicate the
mailbox path or its timing; repeated success is needed. A failure leaves
cursor callback stack/ABI, other concurrency and VDD issues open.
