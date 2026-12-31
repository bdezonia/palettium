# v0347 Isolated RAM fault retry and teardown

Apply over v0346. Build both components on the Watcom host.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-retprobe.sh
    sh dos/build-vmm-retprobe.sh

Use the same disposable stock-VGA 86Box Windows 3.1 snapshot as v0343. Keep D0000-D0FFF free of ROM, EMS, UMB and other users, EMM386 off, and no other diagnostic VxDs or debugger. Preserve other exclusions. Copy build/vxd/PALRET.386 into C:\WINDOWS\SYSTEM and build/dos/PALRET.EXE to A:\ while outside Windows. Under [386Enh] keep

    EMMExclude=D000-D0FF
    device=C:\WINDOWS\SYSTEM\PALRET.386
    display=*vddvga

Cold boot, WIN /3. In the first windowed DOS prompt run

    A:\PALRET.EXE A:\PALRET.TXT

If the two cycles pass, type EXIT and wait for that prompt to close. Open a new windowed DOS prompt in the same Windows session, with the same writable floppy, and run

    A:\PALRET.EXE /END A:\PALRET.TXT

Collect PALRET.TXT. Do not retry failed stages in the same session. Restore the snapshot if the guest hangs. Do not install PALGRAW.386 or replace PALVDBG.386.

The v0343 retirement and context checks gate the new phases. The VxD closes the private D0 page, then services a known write fault by mapping fixed RAM and leaving the original instruction to retry. DOS writes and reads 4096 bytes per pass. The VxD checks backing independently after each closure. The second pass first checks the previous pattern, accounting for the single known MOV. Four faults total include the first two emulated accesses. VM_Not_Executable replaces the mapping with NUL and closes access. Destroy_VM frees the allocation. A read-only /END query reports completion from the next DOS VM, including when Windows recycles the handle. Expect state=9 completed=2 faults=4 detach=3.

This exercises VMM mapping mechanics on D0, with the stock VDD in control of B800. Even a full pass leaves actual B800 integration, VGA latch behavior, and the grabber outstanding.
