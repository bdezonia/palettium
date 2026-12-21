# Windows 3.1 ring-0 VDD service 000A:000D

A caller asks the VDD to check soon whether one windowed DOS VM's display has changed. Two call sites in the Windows 3.1 DDK sample establish the input and how the callers resume. This is source evidence for the interface. The v0309 desktop and DOS handback observations remain the native evidence for Palettium.

## Callers

| DDK routine | When it calls | What it consumes on return |
| --- | --- | --- |
| VGA VDD, `VDD_Int_9` | The INT 09h hook skips the CRTC owner. For a different current VM it alternates eligible keyboard interrupts and requests a check on one phase. | It sets carry and returns to reflect the interrupt. |
| Virtual mouse device, `Int33_Smart_Int` | INT 33h functions 0003h (position/buttons) and 000Bh (motion counters) can reach the call for a VM other than the mouse owner. Notification must be enabled and the skip counter must pass its threshold of three. Mouse initialization enables notification after its VDD version comparison against 030Ah. | It sets carry and returns to reflect the interrupt. |

In both cases EBX holds the current VM handle. The enclosing interrupt hook has a client frame in EBP. The service takes only EBX. Its documented exit has no result and its register-use list is empty. The sample saves the general registers, but its comparisons change arithmetic flags and it does not save and restore EFLAGS. Neither caller branches on the returned flags. Palettium can preserve the caller's whole register/flag frame on normal return. In particular, CF has no service-level success or failure meaning. These are two identified callers, not an exhaustive list of retail or third-party callers.

[Keyboard hook, line 389](https://github.com/joncampbell123/windows_sdk_collection/blob/main/win/3.1/mswin/ddk/386/vddvga/vddint.asm#L389) · [Mouse hook, line 735](https://github.com/joncampbell123/windows_sdk_collection/blob/main/win/3.1/mswin/ddk/386/vmd/int33.asm#L735) · [Mouse version gate, line 291](https://github.com/joncampbell123/windows_sdk_collection/blob/main/win/3.1/mswin/ddk/386/vmd/int33.asm#L291) · [Service, line 806](https://github.com/joncampbell123/windows_sdk_collection/blob/main/win/3.1/mswin/ddk/386/vddvga/vddsvc.asm#L806)

## Observable behavior and reference timing

* A valid non-windowed VM returns normally. A windowed VM with an early check already pending also returns normally and keeps the earlier deadline.
* On a fresh hint for a windowed VM, the VGA sample replaces its usual timeout with a request for five milliseconds of that VM's execution time. It marks recent input and arms a four-poll countdown. These are sample policy values. The caller supplies neither a delay nor a paint deadline.
* Windowed INT 16h keyboard-status polls (AH=01h or 11h) can exhaust that countdown first. The fourth qualifying poll clears the timeout and requests a boosted check. The timer route also rechecks VM state and can postpone a check during video activity.
* The update check clears the recent-action marker. It allows one outstanding display update, tests controller state and video memory changes, and resumes ordinary polling if neither changed. A change schedules a system-VM event. The event validates the target VM and uses `Shell_Event` to send the display-change notification to VMDOSAPP, with a completion callback. The input hook never needs to render pixels, grab the screen, or acquire hardware ownership.

[Timer, change check and event, lines 207–390](https://github.com/joncampbell123/windows_sdk_collection/blob/main/win/3.1/mswin/ddk/386/vddvga/vddproc.asm#L207) · [Keyboard polling, line 415](https://github.com/joncampbell123/windows_sdk_collection/blob/main/win/3.1/mswin/ddk/386/vddvga/vddint.asm#L415) · [VMM timeout units, Norton, Appendix F](https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf#page=367)

## Palettium implementation boundary

`palvddentry.asm` puts the service at slot 13 in the ring-0 table. The strict link leaves that symbol unresolved. The explicitly selected lab link binds `palvupdstop.asm` to the terminal diagnostic. `pal_vdd_public.c` also refuses a direct request through its C dispatcher. The display driver's PM address notification and the grab routine registration are separate entries.

`pal_vdd_system.c` admits only the full-screen system VM and configures public version 0100h. The DDB's SDK version is 030Ah. The mouse sample compares the full EAX returned by Get_Version while Palettium sets AX and preserves the high word. The native desktop runs did not exercise windowed DOS notification. Raising the reported version would change what callers can attempt.

For implementation, identify the VM by its live registry generation and presentation mode. A proven full-screen lifetime can take the ordinary return. A windowed lifetime needs a scheduled change check tied to that generation and a matched consumer for an actual change. Use the existing Win3.1 VM records, outside the chipset backends. Qualify coalescing, clean and dirty checks, outstanding update completion, and timeout cancellation or invalidation on mode change and VM teardown. Exercise handle reuse with a pending callback and verify that no stale action reaches the new VM. The first native observation for this service should distinguish hint, check, and delivery. A desktop/exit rerun cannot distinguish them.

This checkpoint records the contract. The tested lab driver stays installed while the delivery path is developed.
