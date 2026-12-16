/* SPDX-License-Identifier: Apache-2.0 */
/* Only reads the one-shot boot diagnostic; never asks VMM to allocate. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_mem_protocol.h"
typedef struct Bank { unsigned a,b,c; } Bank;

static int query(unsigned n,Bank *b)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_M_AX; r.x.bx=PAL_M_BX; r.x.cx=PAL_M_CX;
    r.x.dx=PAL_M_DX; r.x.si=PAL_M_VERSION; r.x.di=PAL_M_BANK+n;
    int86(0x2f,&r,&r);
    if(r.x.ax!=PAL_M_REPLY || r.x.bx!=PAL_M_VERSION || r.x.cx!=n) return 0;
    b->a=r.x.dx; b->b=r.x.si; b->c=r.x.di;
    return 1;
}
static unsigned long join(unsigned lo,unsigned hi)
{
    return ((unsigned long)hi<<16)|(unsigned long)lo;
}
int main(int argc,char **argv)
{
    const char *name=argc==2?argv[1]:"PALMEM.TXT";
    const char *status="NO RESPONSE / WRONG VERSION";
    FILE *f;
    Bank b[PAL_M_BANKS],again;
    union REGS r;
    unsigned count=0;
    unsigned long verified;
    int rc=2;
    if(argc>2) { puts("Usage: PALMEM [report.txt]"); return 3; }
    f=fopen(name,"w");
    if(!f) { puts("Cannot create report"); return 3; }
    fputs("Palettium v0237 native private page probe\n",f);
    memset(&r,0,sizeof(r)); r.x.ax=0x1600; int86(0x2f,&r,&r);
    fprintf(f,"Windows enhanced-mode detection AX=%04X\n",(unsigned)r.x.ax);
    if(r.h.al!=3 || r.h.ah<10) status="NOT WINDOWS 3.1x ENHANCED MODE";
    else {
        while(count<PAL_M_BANKS && query(count,&b[count])) ++count;
        fprintf(f,"Valid banks: %u/%u\n",count,PAL_M_BANKS);
        if(count==PAL_M_BANKS && query(0,&again) &&
           again.a==b[0].a && again.b==b[0].b && again.c==b[0].c) {
            verified=join(b[4].a,b[4].b);
            fprintf(f,"Status=%u checks=%04X runs=%u\n",b[0].a,b[0].b,b[0].c);
            fprintf(f,"Acquired=%u freed=%u pending=%u\n",b[1].a,b[1].b,b[1].c);
            fprintf(f,"VMM observed page counts: VGA=%u extended=%u\n",b[2].a,b[2].b);
            fprintf(f,"Error=%u block=%u offset=%08lX\n",b[2].c,b[3].a,join(b[3].b,b[3].c));
            fprintf(f,"Verified bytes=%lu expected=%lu\n",verified,PAL_M_BYTES);
            if(b[0].a==PAL_M_PASS && b[0].b==PAL_M_ALL && b[0].c==1 &&
               b[1].a==2 && b[1].b==2 && b[1].c==0 &&
               b[2].a==64 && b[2].b==256 && !b[2].c &&
               !b[3].a && !b[3].b && !b[3].c && verified==PAL_M_BYTES && !b[4].c) {
                status="PASS: NATIVE PRIVATE PAGE BACKING"; rc=0;
            } else if(b[0].a==PAL_M_NOT_RUN || b[0].a==PAL_M_RUNNING) {
                status="NOT COMPLETE";
            } else status="FAIL: NATIVE PRIVATE PAGE BACKING";
        } else if(count==PAL_M_BANKS) status="INCOHERENT RESPONSE";
    }
    fprintf(f,"Result: %s\n",status);
    if(fclose(f)) return 3;
    printf("%s; report: %s\n",status,name);
    return rc;
}
