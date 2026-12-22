# v0333 — Second BIOS video range

v0332 returned 000F. Window A retained 0713h and restored zero. B showed zero at both initialization stages. v0333 keeps that control and reads the seven bytes from 0484h through 048Ah without modifying them. A reads its own DOS mapping before arming and after returning. The VxD samples the current B high alias during the same guarded observations as its cursor. Only A can retrieve the snapshots.

Apply over v0332 and build both components.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the writable floppy. Exit Windows on the stock VGA clone with PALDISP already configured.

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Open one windowed MS-DOS Prompt and run A:\PALDISP /NEW. When armed open one more prompt from Program Manager and leave it open. Return to the first prompt and press Enter. Send A:\PALDISP.TXT. Esc cancels and restores the cursor. Leave PALVDBG.386 unchanged.

Compare A before and after and B at critical and init. Seed qualification expects 18 10 00 for 25 rows and character height 16. Equal values cannot distinguish shared from independently initialized data. Keep native guest writes disabled. The next decision should account for whether a startup stage changes the range.
