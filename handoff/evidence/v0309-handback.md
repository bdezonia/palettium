# Native v0309 handback

Windows reached Program Manager. The operator used only the keyboard in
Windows, moved the mouse after returning to DOS and confirmed that DOS
stayed responsive. The screenshot reads 19:16, green 16h, red 44h.

The appended serial file contains two V 0309 captures. The first is 5504
bytes and contains B8h through BFh page requests, normal exit freeze (04h),
Z, and successful System_Exit and Sys_Critical_Exit records ending in 44h.
The second is 4096 bytes, begins with the same normal-exit freeze and ends
inside the event list. There is no second terminal record in the file.
The status screenshot cannot be assigned to one capture from its values.

In the comparison run the operator opened a Program Manager group with the
mouse, left the group open, and exited Windows using the keyboard. VER
reported MS-DOS 6.22 and the operator could not reproduce the reboot.
The DOS screenshot again reads 19:16, green 16h, red 44h. The new host
serial file contains one v0309 header (00013AF2) and K 19 16 16 04.
It ends after 4096 bytes during the event list. The terminal status for
this run comes from the card screenshot. Its boot log matches the prior
boot log byte for byte and includes successful Final USER initialization.
