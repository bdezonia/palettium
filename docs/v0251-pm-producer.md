# v0251 — cooperating protected-mode producer protocol

Build on v0250's RG_VideoProducer admission/drain contract and
native V86 fence. Original staged Win16 client, Win386 private
PM dispatcher and register marshalling assembly for both sides.
No hardware backend modifications, no production DRV or VDD link
changes, no new dependency on an OEM VDD or VESA.

## Mechanism and boundary

The Windows 3.1 VMM supports distinct V86 and protected-mode API
callbacks in a DDB. A protected-mode client can request a device
API entry with INT 2Fh AX=1684h and BX=device ID; the 16:16
callback is returned in ES:DI. The VMM calls the DDB's corresponding
ring-0 handler with the native VM and client register frame.
Use the existing VDD device ID 000Ah only for the actual selected
Palettium replacement. System VM identity is necessary but does
not identify its particular DRV. Windows 3.x's shared address
space is not a trust boundary between arbitrary Win16 programs.

Microsoft KB Q120079: in low-memory conditions ES can be zero even
if DI is nonzero. Require a valid nonzero selector and externally
qualify the actual endpoint; a SYSTEM.INI filename, API presence,
VM handle, magic or successful HELLO alone is **not** qualification.
A matched installation/loader must provide the endpoint and control
participation. This version does not discover or call an incumbent
OEM API. Neither a DRV locator nor a native proof provider is yet
implemented. Do not treat obscurity of magic as authentication.

The private service contract is limited to cooperating producers
and a closed, qualified platform execution scope, not hostile
Win16 code sharing the system VM. No assumption about client's
return CS:IP from the API thunk is made. The eventual platform
must establish actual call provenance and serialized nonblocking
execution. VMM current-VM observations check consistency, not
exclusivity. Do not assume PM API entry itself proves zero reentry;
the pure mandatory scope proof must qualify the actual entry
context. No private command is callable through the V86 router.

## Wire contract (version 1)

All six values are WORDs. No client pointers, arbitrary VM
handles, physical pages, ports, memory maps or interrupt flags.
The private PM subdispatcher only recognizes pair AX=E7AFh,
BX=504Dh. Other PM functions are forwarded unchanged to the
eventual standard dispatcher. That dispatcher, and the complete
V86/public services, remain unresolved in palvddentry.asm.

| Register | Request | Reply |
|---|---|---|
| AX | E7AFh | 5052h |
| BX | 504Dh | 504Dh |
| CX | 0001h protocol version | 0001h |
| DX | operation | status |
| SI | token low | token low |
| DI | token high | token high |

HELLO=1 (token 0), ENTER=2 (token 0), LEAVE=3 (exact nonzero
token). Replies OK=1, BUSY=2, DENIED=3, BAD=4, FAULT=5.
HELLO OK means compatible cooperating idle endpoint, not physical
ownership; ENTER OK carries the exact fresh 32-bit lease token;
LEAVE OK acknowledges that exact token. BUSY/denial/malformed
request/fault all return zero token. Unsupported version/command
or token shape is BAD after qualification. The protocol does not
use client CF. Native CF is used solely inside the future public
PM dispatcher's private branch, not as client response status.

The server requires the completed SYSTEM phase, actual native
registration, native and registry system identity, exact producer
generation, matching map association, independent caller/scope
proof and fresh actual-system/current VM observations. It applies
only RG_VideoProducer operations; no mapping, scheduler change,
hardware access or new authority from the protocol. It must be
called from the real PM API route. The real context
pal_vdd_pm_context is deliberately undefined in production.

## Whole-operation lifecycle

- Before the driver can touch hardware, bootstrap complete and
  physical system grant verified, qualify native PM routes and
  reopen producer admission in the VDD. The driver binds once by
  HELLO to its already qualified endpoint. Binding while drained
  is allowed; HELLO does not open admission.
- Acquire a fresh lease for the whole hardware operation, not
  each pixel, bank, port or register. Nested public operations do
  not take/borrow/release the outer lease; internal routines run
  within the caller's existing qualified operation boundary.
  Local ACTIVE represents successful admission, not independent
  proof of selectors or ports.
- If VDD needs to switch owners, request drain. If outstanding,
  **defer before suspending the system VM**; the operation must
  be able to finish. Never spin or forcibly clear a pending lease.
  ENTER while valid admission is drained/draining means DEFER.
- Driver finishes all hardware work including saved-under cursor
  restoration, bank state and applicable engine flush, then
  LEAVE. Incomplete work leaves the lease outstanding and
  quarantines the client; no speculative release.
- Once drained, qualify real execution scope and close/verify
  V86 aperture as v0250, plus actual PM selector/port routes and
  other producers, then use RG_VideoMap capture/restore/arm.
  Reopen only when system owns hardware again and all native
  routes are verified. Neither the wire protocol nor the V86
  result suffices as a complete physical fence.

Transport failure can occur after the server acted. There is no
retry, implicit fallback, guessed lease, or forced release:
malformed/lost ENTER reply leaves a potentially active server
lease; malformed/lost LEAVE reply leaves client quarantined with
its uncertain token (hardware must already be complete). A
properly delivered LEAVE can have completed at the server even
when the client does not know. No live recovery protocol is
implemented. Reentry while a transport call is outstanding faults
the local client; a nested begin during a known valid active
outer operation refuses without invalidating that outer lease.
No server calls on local quarantine. No extra ring transition
per framebuffer byte: one ENTER/LEAVE pair per outer physical
operation; actual performance remains to be measured.

## Native bridges, not production linkage

palpm16.asm: Win16 large-model far cdecl routine takes WORD
offset/selector and a far pointer to a **local** six-WORD buffer.
Full EAX..EDI halves, BP/flags and DS/ES/FS/GS preserved;
stack-based arguments, no shared scratch. The local far buffer
is used only for marshalling before/after the indirect far call;
no client address is sent as an API argument. Zero high words
on request. pal_pm_native_exchange refuses zero selector, but
cannot itself check selected device identity. The caller provides
the already qualified immutable endpoint; no lookup or OEM call.
Its return means transport executed, not operation succeeded.

palvpm.asm: private 32-bit subdispatcher saves all native general
registers/flags, takes EBX/EBP from the actual VMM PM API, passes
the VMM client frame to C, returns native CF clear for consumed,
set for unrecognized. C changes only six low register words,
preserving high halves, EBP, reserved slot and all other client
state. It is deliberately **not** PAL_VDD_PM_API, since standard
VDD PM functions must still be handled. No V86 alias or fallback.

## Production integration audit

The current driver cannot simply lease pal_screen_host_bitblt or
wrap individual hardware bus accesses. palddi.c has several
independent physical producers:

| Entry area | Required outer operation boundary |
|---|---|
| Enable(style=0), pal_native_start and chipset session | Before BIOS mode/port/selector/bank/palette startup, through publish/cleanup |
| Disable | Before cursor unbind, BIOS restoration and hardware close; stop callback admission first |
| BitBlt, Pixel, Output, ScanLR, text StrBlt/ExtTextOut, DIB paths | Only when reading/writing screen; include cursor exclusion/restoration and screen-to-memory reads |
| SetPalette/GetPalette/UpdateColors and relevant ColorInfo/Control | Actual physical palette or screen access, not pure memory operations |
| SetCursor/MoveCursor/CheckCursor, UserRepaintDisable and related callbacks | Validate asynchronous/reentrant routes; defer timer/callback work if producer already active |
| Existing INT 2F hook and vendor-assisted mode/repaint callbacks | Independent VDD build must replace ownership assumptions; never stack two ownership mechanisms or reuse S3 OEM workaround |

A central operation coordinator at the OS driver boundary must
cover all these entry classes, including failure and early returns.
Pure memory raster operations need no display lease. Do not put
chipset-specific policy in the shared renderer; no private API
into low-level RG_VramOps or bank callbacks. No new GDI return
semantics guessed on denial: decide which work can defer or
repaint and which must be made unreachable by system scheduling.
A ring-0 scope proof and actual PM selector/port fencing are
still required. Existing DRV stays unchanged until these routes
form a complete coordinated independent build.

## Evidence and next steps

Host loopback tests use the actual system/guest registry, map,
producer and v0250 fence for IBM VGA and ET4000AX. Test unknown
public dispatch, unauthorized same-system and guest callers,
startup phase, malformed requests, high halves, split 32-bit
lease, draining, stale releases, actual fence defer/success,
lost/invalid replies, reentry, incomplete work and no physical
I/O. GNU binutils exact instruction bytes and relocation verify
both halves. No Watcom compile/link or native execution.

Next: design real VMM event scheduling and deferral, qualify
PM endpoint/provenance and native alias/port rules, build the
whole-operation coordinator and separate independent DRV build
rather than patching OEM paths. Continue page resolver, physical
I/O and lifecycle routing; public VDD and grabber contracts remain.

## Interface references

- Thielen/Woodruff, Writing Windows Virtual Device Drivers (1993),
  chapter 4, V86/PM API and client register structure:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Microsoft KB Q120079, PM callback selector failure:
  https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/120079
- Norton, Writing Windows Device Drivers (1992), display ownership
  notifications and protected-mode API description:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf

Facts only; no donor implementation code or assets incorporated.

Full host regression succeeded (354 PASS lines). Native plan
162 jobs, listing/mock orchestration only. GCC freestanding 32-bit
syntax and frame/word assertions pass with minimal limits.h and
far/cdecl stand-ins; not a Win16 compiler qualification.
