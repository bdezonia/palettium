# v0332 — BIOS cursor at guest startup

The maintainer's v0331 report showed independent 0713h and 0D29h values and successful restoration. Both prompts existed before the markers. This follow-up starts the second guest after arming the first. All PALDISP reports reuse PALDISP.TXT.

Apply over v0331. Build both components from the Watcom environment.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the writable floppy. On the stock VGA clone with PALDISP already configured, exit Windows and run

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Open one windowed DOS prompt and run A:\PALDISP /NEW. When armed, open a second MS-DOS Prompt from Program Manager. Leave it open at the prompt. Return to the first window and press Enter. Send A:\PALDISP.TXT. Esc restores the marker on cancellation. If arming fails send the screen message. Leave PALVDBG.386 unchanged.

The first guest sets its unused page 7 cursor to 0713h and restores it before writing the report. The VxD verifies the marker and samples only that cursor word through the current high alias. Sampling requires the v0328 mapping pattern. Only the owner can collect the next guest's two samples. Extra guest creation or premature destruction invalidates the observation. Flags 000F mean one new guest and valid critical, init and return samples. A zero word is valid. Neither outcome establishes ownership of all registered ranges or authorizes native writes. The stock VDD may already have initialized the word when PALDISP receives control.
