# v0305 — Win3.1 display-driver address notification

## Native evidence from v0304

The 1 MiB ET4000AX completed four DOS qualification passes. The text and
planar memory passes preserved the full VRAM image. Separate passes
preserved all four latch bytes in each mode. AC16 and AC17 read back zero
before and after the zero writes in every pass. The KEY inventory and
palette checks passed. DOS restored mode 03, page zero, and returned
exit code 0. [DOS report](../handoff/evidence/v0304-PALVCTX.TXT)

The v0304 status card froze at 65:0C. That site runs after validating the
protected-mode client frame for the current system VM. The v0304 binary
had no selected PM request handler. Only AL was captured. The red 42h
records the original refusal and the VDD's completed handback on the abort
path. Normal Windows exit still needs a desktop test.
[Status screenshot](../handoff/evidence/v0304-184951-status.webp)

The supplied BOOTLOG is byte-identical to the v0303 copy. Its final record
is LoadSuccess = DISPLAY.drv with no INITDONE=Display. The status card
supplies the new execution evidence. [Boot log](../handoff/evidence/v0304-005143-BOOTLOG.TXT)

## System-only contract

Win3.1 documents DspDrvr_Addresses as PM function 000Ch with DX zero.
BX gives a latch offset and DS:SI refers to the display driver's
save-screen-bits status. The reply copies BX into AX. The VDD would
need to invalidate that status if it took the driver's offscreen pages.
[VDDSVC.ASM interface and discussion](https://wuffs.org/blog/windows-3x-graphics)

The Win3.1 system platform keeps all video memory with the sole system
VM, vetoes guest creation, and preserves the contents of its own latch
scratch location. It can honor this notification without retaining or
dereferencing a client pointer. The PM transport checks the owner and
the frame again before publishing changes. The handler accepts exactly
AX=000Ch and DX=0 and preserves the rest of EAX, the other registers,
and client flags. Multi-VM operation will require an independent policy
for client pointer lifetime and save-bits invalidation before sharing pages.

## Reading the v0305 result

* 65:xx with green yy gives the refused PM function AX=yyxx. A repeat of
  000Ch here means the system-only policy declined the caller's state.
* 6A:xx with green yy gives nonzero DX=yyxx for the address notification.
* 62:00 identifies a PM transport failure, including frame validation or
  reply publication. Other first-failure codes keep their existing meanings.

Both selected host board fixtures exercise the native PM entry with an
ordinary offset, FFFFh, zero and an unchanged AX. The test compares the
whole saved frame and counts writes, including cases with incoming carry
set and clear. It also exercises nonzero AH, nonzero DX, a different
function, termination and a pending guest veto. These are host tests.
The next native milestone is Program Manager followed by a normal exit to DOS.
