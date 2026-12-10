/* SPDX-License-Identifier: Apache-2.0 */
/* Explicit DOS-side reader. All file I/O takes place in DOS, not VMM. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/palquery.h"

int main(void)
{
    static const char *names[16]={
        "Sys_Critical_Init","Device_Init","Init_Complete","Sys_VM_Init",
        "Sys_VM_Terminate","System_Exit","Sys_Critical_Exit","Create_VM",
        "VM_Critical_Init","VM_Init","VM_Terminate","VM_Not_Executable",
        "Destroy_VM","Message 0Dh","Message 0Eh","Message 0Fh"
    };
    union REGS r;
    FILE *f;
    unsigned i, flags, seen;
    int result=2;
    const char *status="NO RESPONSE";
    f=fopen("PALVMM.TXT","w");
    if(!f) { puts("Cannot create PALVMM.TXT"); return 3; }
    fputs("Palettium v0229 native lifecycle query\n",f);
    memset(&r,0,sizeof(r));
    r.x.ax=0x1600;
    int86(0x2f,&r,&r);
    fprintf(f,"Windows enhanced-mode detection AX=%04X\n",(unsigned)r.x.ax);
    if(r.h.al!=3 || r.h.ah<10) {
        status="NOT WINDOWS 3.1x ENHANCED MODE";
    } else {
        memset(&r,0,sizeof(r));
        r.x.ax=PAL_Q_AX; r.x.bx=PAL_Q_BX; r.x.cx=PAL_Q_CX;
        r.x.dx=PAL_Q_DX; r.x.si=PAL_Q_SI; r.x.di=PAL_Q_DI;
        int86(0x2f,&r,&r);
        fprintf(f,"Reply AX=%04X BX=%04X CX=%04X DX=%04X SI=%04X DI=%04X\n",
                (unsigned)r.x.ax,(unsigned)r.x.bx,(unsigned)r.x.cx,
                (unsigned)r.x.dx,(unsigned)r.x.si,(unsigned)r.x.di);
        if(r.x.ax==PAL_Q_REPLY && r.x.bx==PAL_Q_SI) {
            flags=r.x.dx; seen=r.x.cx;
            fprintf(f,"System handle validated: %s\n",flags&1?"yes":"no");
            fprintf(f,"Qualified sequence: %s\n",flags&2?"yes":"no");
            fprintf(f,"This is recorded guest: %s\n",flags&4?"yes":"no");
            fprintf(f,"Lifecycle stage=%u Guest stage=%u\n",
                    (unsigned)r.x.si,(unsigned)r.x.di);
            for(i=0;i<16;i++)
                fprintf(f,"%02u %-22s %s\n",i,names[i],
                        seen&(1u<<i)?"seen":"not seen");
            status="RESPONSE, SEQUENCE INCOMPLETE"; result=1;
            if((flags&~7u) || r.x.si>4 || r.x.di>2)
                status="RESPONSE, INVALID FIELDS";
            else if((flags&3)==3 && (seen&0x038e)==0x038e) {
                status="PASS: QUALIFIED NATIVE LIFECYCLE"; result=0;
            }
        }
    }
    fprintf(f,"Result: %s\n",status);
    if(ferror(f)) { fclose(f); puts("Cannot write PALVMM.TXT"); return 3; }
    if(fclose(f)!=0) { puts("Cannot close PALVMM.TXT"); return 3; }
    printf("%s - see PALVMM.TXT\n",status);
    return result;
}
