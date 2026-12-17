# v0259 — physical owner port routing and access-state observation

Continue the ordinary VDD ownership route of v0257/v0258. No
private client selectors, per-render protocol or permanent client mapping.

## Native port completion

The existing VMM callback receives EAX/EBX/ECX/EDX. After checking
the claimed port inventory, exact scalar type and serialized callback
scope, the dispatcher selects the actual current physical owner or
the existing private guest model. The physical path is associated
with the same resident PAL_Win31VddContext that backs the owner
manager, matching control, bus, registry and shared map; it additionally
checks the native current VM and idle resident bus. No arbitrary
guest port or fallback to hardware for a failed private operation.

Supported owner operations: true byte IN and OUT, and word OUT to
the four ordinary VGA indexed port pairs (SEQ, GC, mono/color CRTC).
The latter issues one native OUT DX,AX, not separate traps. Only AL
is replaced on input; OUT preserves the full accumulator. Ordinary
six-bit VGA DAC semantics remain the board qualification contract.
Actual forwarded AC/DAC bytes feed the existing pal_vga_access_observe
tracker in bus order. No duplicate model of hardware register state,
no hidden probe reads or writes on the owner path. Internal save and
restore are not guest events. A nonowner continues to use the private
model, which has no physical I/O. Unqualified types and ports are
refused. Keep trapping owner ports so access events are not lost.

Primary reference: Microsoft Windows 3.0 DDK Virtual Device
Adaptation Guide, chapters 18 and 20, especially sections 20.1–20.3
(I/O hooks, callback registers, local/global trapping, Simulate_IO):
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
The documented Simulate_IO tail transfer is the normal eventual
route for other valid nonbyte I/O; it has not been installed here.

## Physical aperture hazard — do not silently assume scratch survives

The earlier native page fault helper can grant an A0..BF identity
mapping to the owner. Once a VM can write directly, it can change
memory without an intercepted byte transaction. Bank/plane selection
can alias the scratch row required to save the hardware latches.
The actual page resolver now requires the same resident context,
checks current ownership and invalidates scratch knowledge before an
attempt at mapping. Nonowners cannot invalidate it by a rejected page
fault. Incomplete resolution is terminal. The generic raw mapper is
still available to low-level tests, not a separate client route.

This deliberately exposes an outstanding integration requirement:
until a real reserved scratch address contract or another qualified
latch strategy exists, an owner that has gained direct writable
video memory cannot be captured by the strict existing latch-save
algorithm. Do not treat the current staged implementation as a
runtime-ready full-screen driver. Never fake knowledge of the old
scratch data, or overwrite a random visible row.

There is period precedent for coordinating a scratch address between
the display driver and VDD, and avoiding sharing unwanted video
memory: see the analysis of DspDrvr_Addresses and the Windows 3.1
VGA VDD in https://www.os2museum.com/wp/windows-3-x-vddvga/comment-page-1/
(section "It's a Tie"). This secondary source also explains why the
Microsoft VGA-specific split CRTC/MemC owner scheme is not necessary
for a simpler SVGA baseline. It does not prove the meaning of every
OEM VDD's latch address or that DOS clients reserve arbitrary VRAM.

Next prioritize a **real scratch reservation and access contract** for
the Palettium system driver, including mode/layout and bank bounds,
then a defensible strategy for arbitrary foreground DOS VMs. Keep
full-screen single ownership; do not duplicate Microsoft's split
owner scheme. Public display-driver notifications and the critical
section/save/restore contracts are described by the period adaptation
guide, INT 2F functions 4000h–4007h:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/
These are public, documented semantics, not a new private render
handshake. Do not assume enabling VM-assisted save/restore is
required for all boards or silently adopt its separate semantics.

## Validation scope

Host native-shaped dispatch reaches the actual resident bus mocks
and shared access tracker. Exercises VGA and ET4000 owner input,
one indexed word OUT, partial DAC and AC transitions through two
full ownership switches, exact current VM/registration, unsupported
requests, no physical nonowner access, contradictory DAC evidence
and requalification at an actual DAC address write, and refusal to
capture unknown scratch after a real modeled page grant. Existing
private port regressions are retained. Native instructions are
byte-audited, not run in Win386. Selected DDB platform/router,
public services, broader I/O and guest fault completion remain open.
