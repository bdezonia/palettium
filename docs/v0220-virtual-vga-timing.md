# v0220 — virtual raster timing and status polling

A background VM must be able to poll 3BA/3DA without borrowing
the physical owner's raster, touching physical ports, or forcing
a scheduler switch merely to read the Attribute Controller status.

IBM VGA Input Status Register 1 defines bit 3 for vertical
retrace and bit 0 for inverted display enable (reference below).
Our first implementation is a normalized synthetic raster,
not cycle-exact electrical blanking or sync emulation.

## Architecture

vga_timing.[ch] is OS-neutral C89. No OS timer, wall-clock
call, port access, thread, allocation, or chipset-dependent
code. One PAL_VgaTiming per VM stores an explicit normalized
profile and the phase within that frame. The profile specifies
horizontal total/active counts in character clocks, vertical
total/active physical scan lines, and a half-open vertical
retrace interval within the non-display region.

The OS scheduler supplies *elapsed character clocks* via
pal_vga_timing_advance, using its chosen VM time policy and
timebase conversion. Elapsed zero leaves phase unchanged;
multi-frame increments and the full unsigned-long range are
handled by reduction before addition. Both raster axes
are bounded to 8192 counts (maximum frame ticks 2^26).
No read-count-based advancement or fabricated alternating
polling bits. Repeated reads at the same virtual time return
the same result. The scheduler must advance time while
servicing tight polling loops, at sufficient granularity to
observe the expected transitions; advancing only on BIOS timer
ticks or only when the VM voluntarily yields is not sufficient.
Conversion from a VM clock, sub-tick remainder, timer scheduling,
and pause policy belong to the OS adapter and are not yet wired.

The provider returns bit 0 outside the normalized active
display rectangle, bit 3 during the vertical retrace interval,
and zero for other bits by explicit synthetic policy. It models
timing of the display-enable window, not actual screen content,
overscan colors, DAC diagnostics, sequencer screen-off or PAS
blanking behavior. It does not emulate status 0, interrupt
generation, horizontal sync pulses or exact comparator delays.
It accepts only the active color/mono status alias from the
saved Misc register; the existing guest-port observer owns
the AC flip-flop reset on successful reads.

The status callback now receives the exact saved register
image as well as the port. A timing provider bound to a
different VM returns failure, leaving the value and hidden
phase unchanged. Existing ownership gate still denies access
to a physical owner. Failed timing lookup is unsupported,
not damage to the register/memory snapshot.

Initialize/rebase explicitly with qualified timing and a
known logical phase. Invalidate using pal_vga_timing_forget
when mode/clock changes or private storage is repurposed;
rebase after capture if timing changed. This lifecycle belongs
to the OS adapter, which must serialize clock advances,
capture, rebinding and port access. This module does not
infer changes to physical timing from memory access, and
does not promise the virtual phase continues seamlessly into
the physical raster at grant. Native frame phase is not
restored by the hardware context transaction.

## Obtaining a profile

An adapter may provide a normalized profile for a qualified
mode, independent of chipset. pal_vga_timing_vga_profile
also translates the ordinary non-interlaced baseline VGA
CRTC subset: horizontal total (+5), horizontal display end
(+1), vertical total (+2), vertical display end (+1),
overflow bits 8/9, and vertical retrace start and four-bit
end comparator. Recognizes low-nibble wrap within a frame.
Refuses equal retrace endpoints, crossing the frame boundary,
invalid or unordered totals, sync disabled, divided scan
line clock, double scan and horizontal skew cases instead of
guessing. Caller must establish that the board timing lacks
extension bits or clock reinterpretation; this function does
not detect ET4000AX extended timing or calculate the dot
clock frequency. No VESA or fixed 60 Hz assumption.

The existing conservative guest-port model refuses CRTC timing
writes and clock changes, so the profile stays stable while a
guest performs accepted background port transactions. Changing
timing in a future model must also update/rebase the timing
provider as part of that transaction.

## Tests and limitations

Host tests independently check every character-clock position
in three 400/480/768-line profiles (178,000 positions), both
vertical overflow bits, wrapped retrace comparator, phase wrap,
maximum profile, large elapsed counts, repeated reads, rejected
profiles and inactive aliases. Two independent timing objects
advance without influencing each other.

Real owner manager tests on IBM VGA and ET4000AX check:
wrong VM callback and physical owner denied; unsupported
status access leaves output and AC phase intact; active
read resets AC phase; display/retrace transitions; no
physical port or aperture access during background reads;
restored AC phase and independent timing state on grant.
The mock uses a separately supplied qualified synthetic profile,
not fabricated timing decoded from its random register fixture.

No native utility or production driver change. Next:
consolidated native qualification (DAC policy, reserved bits,
post-write latch retention, ET KEY and status behavior),
public VMM clock/trap/memory adapter. PALPROBE loader remains
pending. No independent VDD is yet running under Windows.

## Reference

IBM VGA/XGA Technical Reference, May 1992 preliminary draft:
VGA Function pp. 2-45 (Input Status 1), CRTC register
definitions pp. 2-64 onward; pp. 2-76 (vertical counter clock).
https://ardent-tool.com/video/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf
