# v0316 — test display-change delivery inside a DOS window

The maintainer confirmed both v0315 Linux checks passed. The new experiment exercises a Palettium priority event, shell notification and matched completion in Windows 3.1 Enhanced mode. A separate stock-VGA VM configuration supplies a working DOS window. The system-only v0309 installation is still the native baseline.

## Build on the Watcom host

Apply this overlay over v0315, then run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

This builds and audits the opt-in VxD and builds its DOS client. Install `build/vxd/PALDISP.386` as `C:\WINDOWS\SYSTEM\PALDISP.386` and `build/dos/PALDISP.EXE` as `C:\PALDISP.EXE`.

## Run in 86Box

1. Use a clone of the ET4000AX Windows 3.1 VM. At DOS edit the clone's SYSTEM.INI. Use the stock VGA display driver and its matching stock grabber. In [386Enh], set the single display line to `display=*vddvga` and add `device=C:\WINDOWS\SYSTEM\PALDISP.386`. The original VM retains its installed PALVDBG.386.
2. Cold boot the clone, type `WIN /3` at DOS, then open **Main → MS-DOS Prompt** in Program Manager. If the prompt fills the screen, press Alt+Enter so the desktop and DOS window are both visible.
3. At the Windows DOS prompt type `C:`, then `CD \`, then `PALDISP.EXE`. Leave that window active. The client prints a line of digits and letters, requests one display notification for its own VM and polls the reply for up to ten seconds. Note whether the line appeared in the window.
4. Record the final message or send `C:\PALDISP.TXT`. Expected result is `PASS: WINDOW DISPLAY EVENT ACKNOWLEDGED` and `Stage=3` with a nonzero ticket. A queued timeout (1), shell completion timeout (2), refused/failed delivery or visible corruption is useful evidence. If Windows fails to load the probe, report the startup message. If the build or pack fails, send its output; retain PALDSRAW.386 for inspection.

## What the result establishes

The probe's DOS request starts the same event transport linked into Palettium's VDD. The code posts to the system VM with VMM 0001:0014 and then validates the live guest before sending display change 041Ah to SHELL 0017:0002. Carry clear on the initial shell call means queued. A pass requires the distinct completion callback with carry clear and the same ticket. The completion uses EDX for identity. EBX may refer to another VM. The probe invalidates tickets on guest suspension/termination/destruction and shutdown. The stock VDD can repaint independently, so the printed line alone cannot establish delivery.

The v0315 session can submit its frozen frame through pal_win31_vdd_queue_frame from a provider's changed-frame check. It publishes the display ticket before submitting. The completion advances the acknowledged frame only on success. Tests exercise immediate post refusal, callback failure, retry, acknowledgment and a delayed event after mode change. When native guest execution is enabled, the update provider must also maintain ordinary polling and handle a failed submission or completion. The selected system-only VDD does not install this provider.

The next integration step is the native VM-execution timer and qualifying INT 16h poll hook. Final VDD qualification still requires a live Palettium-owned windowed DOS guest, its grabber, and observation from hint through changed-frame delivery.

The corresponding retail control flow is in [v0312](../docs/v0312-retail-update-soon.md) at WIN386.EXE offsets 37AC7h through 37B8Fh. The [Microsoft VxD Adaptation Guide](https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/) describes the priority-event and SHELL_Event callback conventions. Watcom raw linking, LE packing and the actual Windows run are maintainer-side checks.
