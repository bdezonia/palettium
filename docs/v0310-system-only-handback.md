# v0310 — system-only desktop and DOS handback checkpoint

The installed v0309 PALVDBG.386 reached Program Manager and returned to
responsive DOS in two operator-reported Enhanced-mode cases on the 86Box
ET4000AX with the stock VGA display driver and grabber.

| Windows input | Observed after keyboard exit |
| --- | --- |
| Keyboard only | Moving the mouse in DOS left DOS responsive. |
| Opened a group with the mouse and left it open | VER reported MS-DOS 6.22, the boot-log copy succeeded, and the operator could not reproduce the reboot. |

Both screenshots show 19:16 with green 16h and red 44h. The card reports
a normal exit and successful VDD restore/release. The historical reboot
remains unexplained. This qualifies the two tested system-only workflows.
Real DOS VM ownership and switching remain separate milestones.

The [capture notes](../handoff/evidence/v0309-handback.md) identify which
serial records are complete. The latest [serial file](../handoff/evidence/v0309-mouse-serial.log)
ends before the terminal records. The [DOS screenshot](../handoff/evidence/v0309-205906-status.webp)
supplies the terminal status for that run.

This overlay records evidence and documentation only. Keep the installed
v0309 binary as the native reference. Resume with the shared Win3.1 VDD
service and matched display/grabber interfaces. Establish the caller,
register/flag contract, and required update behavior for Check_Update_Soon
before replacing the strict service refusal.
