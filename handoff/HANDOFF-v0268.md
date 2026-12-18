# v0268 — bounded V86 byte instruction completion

Read docs/v0268-v86-byte-completion.md. Shared C89 normalized x86
V86 decoder, trusted exact byte fetch, all 16-bit ModRM memory
forms and eight byte regs, absolute AL and immediate memory MOV,
one optional segment override. A pure decoded event and distinct
retirement; private Win31 page adapter calls the actual exact
private VGA guest binding and completes saved IP and destination
byte only after success. Exact registry lifetime ref and page
match. Unsupported/truncated/frame/fault cases do not retire.
Model tests include all operand forms and real IBM/ET4K image
updates, isolated from aperture. No native success inferred.

Period Win3.1 references corroborate the page-only callback, VM
control block client pointer and saved-IP strategy. Next qualify
exact 3.1 client-frame layout, stable code fetch and publication
in an isolated non-VGA V86 hook probe with known MOV sequences.
Then bind actual live byte/latch/scratch transaction and expand
instruction classes on evidence. Current native owner route
still DIRECT only; MEDIATE remains terminal. No production
installation, no native repeat requested for this overlay.
