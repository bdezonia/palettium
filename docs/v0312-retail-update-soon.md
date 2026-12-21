# Check_Update_Soon in the supplied Windows 3.1 executable

The inspected WIN386.EXE is 544789 bytes, SHA-256
`6006860ae1003114583d70a1c6447247e1280a99633202912092a5f06a0c22a5`.
Offsets below are hexadecimal file offsets in that exact executable. The MZ header points to a W3 directory at 6800h with 29 entries. The VMD and VDDVGA entries point to LE headers at 26C00h and 30C00h. Their first objects are executable and their physical pages are sequential.

## Caller evidence

| W3 module | File offset | Object 1 offset | Verified control flow |
| --- | ---: | ---: | --- |
| VMD | 27274h | 0274h | DOS mouse functions 0003h and 000Bh reach the owner, notification-enable and skip-counter tests. The eligible path skips the mouse owner, requires the enable byte and calls on a counter above three. It retains EBX. |
| VDDVGA | 34C60h | 2C60h | The keyboard path compares EBX with the CRTC owner, skips the owner, then toggles one byte to select alternate eligible interrupts. It retains EBX. |

These are the only two literal direct VxDCall encodings for 000A:000D in this image. Both instructions consume six bytes. At file offsets 2727Ah and 34C66h, respectively, the following instructions set carry and return. The caller consumes no result from the service. VMD's initialization at 280A4h calls VDD_Get_Version, compares the entire EAX with 030Ah, and enables notification on an unsigned greater-than-or-equal result. Stock VDDVGA sets AX to 030Ah at 35CD8h. The service under study uses EBX as the VM handle, preserves the general-purpose registers, and gives callers no defined CF status. Its comparisons alter flags.

## Provider and delivery evidence

The first VDDVGA export identifies the DDB at 38704h. Its table at 386CCh has 14 slots. Slot 0Dh at 38700h contains object offset 3F0Eh, locating the service at file offset 35F0Eh.

* At 35F0Eh the provider saves the general registers and forms the per-VM record from EBX. It exits for an already pending input hint or a non-windowed VM. Otherwise it cancels the ordinary timeout, requests five milliseconds of VM execution time through VMM service 0001:003D, saves the timeout handle, marks recent input and initializes the poll counter to four.
* The INT 16h path at 34C68h counts windowed AH=01h or 11h polls only while recent input is marked. At zero it clears the marker, calls the same timeout cancellation routine (37B28h), sets the boost bit, and invokes the change check (37A84h).
* The timer callback at 37A4Ch clears the timeout handle, checks the mode/window state and can defer for video activity. The change check at 37A84h clears the recent-input marker, tests for an outstanding update and queries display state and video-memory changes. The changed path requests a priority VM event. Its delivery routine at 37B37h validates the target and calls SHELL service 0017:0002 at 37B61h. The unchanged path returns to ordinary polling.

The [v0311 DDK references](v0311-check-update-soon.md) identify the corresponding named routines. This static comparison confirms both call patterns and the provider in the supplied build. The counts cover this file only. A call from the embedded stock VDD describes stock behavior when that VDD is selected. It does not show that Palettium registered the same interrupt hook or that either call occurred during the v0309 runs.

## Implementation consequence

Implement the input hint against a live VM generation and its presentation mode. A windowed request needs a coalesced early change check and a consumer for a real display change. The timer and the fourth-poll shortcut must retire the same pending check. Qualify teardown, stale callbacks and the no-change branch before enabling a general handler. The current installed system-only driver remains the v0309 reference.
