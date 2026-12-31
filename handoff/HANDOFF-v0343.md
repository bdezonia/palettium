# v0343 Controlled V86 page fault observations

Apply over v0342. The diagnostic reuses the isolated PALRET sequence and the v0342 clock. It samples VM control block DWORD zero, cached system milliseconds, VMM reentry count and debugger indication at ARM, the write fault, the read fault and FINISH. The test refuses debugger or reentry observations. Identical tick samples are valid. The raw status word is observational. No result proves the absence of an interrupt shadow for unrelated DOS programs.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-retprobe.sh
    sh dos/build-vmm-retprobe.sh

Use only the disposable 86Box stock Windows 3.1 VDD snapshot from the v0272 PALRET test. Keep PALVDBG.386 unchanged and never install PALGRAW.386. Disable EMM386 and other upper memory managers, check D0000-D0FFF is free of ROMs, UMBs and EMS, and remove other diagnostic VxDs. No debugger or memory scanner. Before Windows starts copy build/vxd/PALRET.386 to C:\WINDOWS\SYSTEM and build/dos/PALRET.EXE to A:\. Keep the following in SYSTEM.INI under [386Enh] with any prior exclusions preserved.

    EMMExclude=D000-D0FF
    device=C:\WINDOWS\SYSTEM\PALRET.386

Cold boot, start WIN /3, open the first windowed MS-DOS Prompt and execute once.

    A:\PALRET.EXE A:\PALRET.TXT

Collect PALRET.TXT even on refusal. Check BX=0343, two faults and two completed instructions, DX:AX=12365A7B and all four context rows. If it hangs, restore the snapshot. See docs/v0269-native-retirement-probe.md for the isolation requirements. Do not apply this exclusion to normal builds.

Service references: [VMM table](https://fd.lod.bz/rbil/interrup/windows/20_vx0001.html) and [Virtual Device Adaptation Guide](https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/) for Get_VMM_Reenter_Count and Test_Debug_Installed. Compare the fault samples with ARM and FINISH before changing any native guest policy.
