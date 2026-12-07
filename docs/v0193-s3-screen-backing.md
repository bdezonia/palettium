# v0193 — Preserve the S3 Enhanced Windows framebuffer across DOS ownership

## Native evidence from v0192

- DOS return improved compared with v0191, but the user reports remaining
  corruption; moving windows repaints the affected pixels.
- The repeat is eight pixels wide, primarily two damaged slots in each
  group below roughly row 51. The bottom edge is row 204, near x=512:
  offset 204*640+512 = 131072 bytes (two 64 KiB banks).
- All 21 reported mode registers match startup at the first task-time
  switch snapshot. At ordinary exit CR35 and CR6A both read bank 2;
  CR6A readback can alias legacy bank selection. The mode restore callback
  and state recapture each occurred once with zero reported errors.
- This strongly suggests planar DOS text memory writes into packed Windows
  framebuffer storage (32 KiB text aperture times four interleaved planes),
  not a pitch or DAC programming defect. It does not prove the exact
  mechanism of the OEM VDD's memory save/restore.

## Ownership and storage

The documented Windows 3.x INT 2F 4001/4002 notifications give the display
driver the outgoing/incoming hardware ownership boundaries. See the
Windows 3.0 DDK Display Driver Adaptation Guide, VM switch section,
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/ .
4001 has a finite completion deadline; 4002 follows hardware restoration.
The private OEM mode callback alone does not guarantee pixel preservation.

Allocate ten independent resident chunks during normal Enhanced Enable
(9 x 32768 + 12288 = 307200 bytes). Win16 global allocation, lock and
page lock all succeed before registration; rollback releases every
successful allocation. Page lock is needed because callbacks cannot
fault pages in, and ordinary GlobalLock is not sufficient for that.
No allocation, Windows/DOS calls, or file traces in 4001/4002.
The backing implementation is Win16-platform-independent C89.

4001: stop physical cursor timer, validate live layout, exclude cursor
compositor, invalidate bank cache, copy visible surface using the existing
bank-splitting block callbacks and redirect storage callbacks to RAM.
Keep all logical drawing, cursor saved-under and palette index state;
palette changes are stored without accessing the physical DAC.

Private VDD 0Ah callback: unchanged canonical mode and palette reentry,
0Dh recapture. No image replay before VDD finishes its own memory work.

4002: validate expected live packed layout (ignore actual bank bits),
replay current GDI palette, restore the complete visible image, return
storage callbacks to physical hardware, invalidate cached bank, resume
cursor timer. Duplicate notifications do not duplicate save or replay.
Do not touch offscreen video memory. No new acceleration or renderer.
On unsafe ownership/layout failure, quarantine physical access and
report error in ordinary task context. Teardown discards a suspended
image without replay to unowned hardware.

Foreground drawing has no extra framebuffer copy. Cost is 300 KiB
resident memory plus one read and one write of visible VRAM per full
switch. Native callback timing, page-lock API/imports and correctness
still need the actual Watcom/86Box test.

## Host checks

- Native C bridge mock: complete 307200-byte comparison after a simulated
  128 KiB DOS overwrite; unchanged foreground dispatch; RAM updates
  crossing both a 32 KiB chunk and 64 KiB bank boundary; last visible
  pixel; duplicate events; repeated switches and changed first pixel;
  no physical access while background; faulted-layout quarantine and
  allocation failure cleanup. Existing lifecycle/reentrancy cases retained.
- Actual session palette test defers hardware updates and replays current
  logical colors without VRAM access.
- Existing shared renderer, ET4000AX and planar behavior unchanged.

## Native checkpoint

Same INI, Enhanced, S3Accel=0; build PS3T6431.DRV and boot. Full-screen
MS-DOS Prompt, DIR, EXIT, inspect desktop before moving anything. Repeat
once with a changed desktop if clean. The log should show BACKING BLOCKS
000A, SCREEN SAVES and REPLAYS equal and nonzero, SCREEN ERRORS 0000.
If corrupt, note whether lines change and send PALLOG.TXT. No routine map
or Standard tests. Only after clean DOS switching pursue Enhanced engine.
