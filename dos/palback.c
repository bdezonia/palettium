/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_back_protocol.h"
typedef struct Bank { unsigned epoch,a,b,c; } Bank;
static int query(unsigned n,Bank *b)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_B_AX; r.x.bx=PAL_B_BX; r.x.cx=PAL_B_CX; r.x.dx=PAL_B_DX;
    r.x.si=PAL_B_VERSION; r.x.di=PAL_B_BANK+n;
    int86(0x2f,&r,&r);
    if(r.x.ax!=PAL_B_REPLY || r.x.bx!=PAL_B_VERSION) return 0;
    b->epoch=r.x.cx; b->a=r.x.dx; b->b=r.x.si; b->c=r.x.di;
    return 1;
}
static unsigned long join(unsigned lo,unsigned hi)
{ return (unsigned long)lo|((unsigned long)hi<<16); }
int main(int argc,char **argv)
{
    const char *name=argc==2?argv[1]:"PALBACK.TXT";
    const char *status="NO RESPONSE / WRONG VERSION";
    unsigned count=0,attempt,i;
    Bank b[PAL_B_BANKS],last;
    union REGS r;
    int coherent=0,rc=2;
    FILE *f;
    if(argc>2) { puts("Usage: PALBACK [report.txt]"); return 3; }
    f=fopen(name,"w");
    if(!f) { puts("Cannot create report"); return 3; }
    fputs("Palettium v0238 native VM backing lifecycle probe\n",f);
    memset(&r,0,sizeof(r)); r.x.ax=0x1600; int86(0x2f,&r,&r);
    fprintf(f,"Windows enhanced-mode detection AX=%04X\n",(unsigned)r.x.ax);
    if(r.h.al!=3 || r.h.ah<10) status="NOT WINDOWS 3.1x ENHANCED MODE";
    else {
        for(attempt=1;attempt<=3;++attempt) {
            count=0;
            for(i=0;i<PAL_B_BANKS;++i) {
                if(!query(i,&b[i]) || !b[i].epoch ||
                   (i && b[i].epoch!=b[0].epoch)) break;
                ++count;
            }
            if(count==PAL_B_BANKS && query(0,&last) && last.epoch==b[0].epoch &&
               last.a==b[0].a && last.b==b[0].b && last.c==b[0].c) {
                coherent=1; break;
            }
        }
        fprintf(f,"Coherent banks: %u/%u\n",count,PAL_B_BANKS);
        if(coherent) {
            unsigned long generation=join(b[4].a,b[4].b),last_gen=join(b[7].a,b[7].b);
            fprintf(f,"Epoch=%u flags=%04X tagged=%u peak live=%u\n",b[0].epoch,b[0].a,b[0].b,b[0].c);
            fprintf(f,"Guests created=%u initialized=%u destroyed=%u\n",b[1].a,b[1].b,b[1].c);
            fprintf(f,"Leases acquired=%u freed=%u pending=%u\n",b[2].a,b[2].b,b[2].c);
            fprintf(f,"Attached=%u stopped=%u normal terminations=%u\n",b[3].a,b[3].b,b[3].c);
            fprintf(f,"Current generation=%lu stage=%u last generation=%lu\n",generation,b[4].c,last_gen);
            fprintf(f,"Missed=%u refused=%u allocation failures=%u\n",b[5].a,b[5].b,b[5].c);
            fprintf(f,"Probe faults=%u hardware attempts=%u tag checks=%u\n",b[6].a,b[6].b,b[6].c);
            /* Require actual concurrent guests + retirement, not simply
             * a successful one-guest boot. Allow additional clean guest
             * lifetimes, while exact total and outstanding leases agree. */
            if(b[0].a==PAL_B_ALL && b[0].c==3 && b[1].a>=2 &&
               b[1].b==b[1].a && b[1].c>=1 && b[1].c+1u==b[1].a &&
               (unsigned long)b[2].a==(unsigned long)b[1].a+1UL &&
               b[2].b==b[1].c && !b[2].c && b[3].a==2 &&
               b[3].b==b[1].c && b[3].c==b[1].c && b[0].b==b[2].a &&
               !b[5].a && !b[5].b && !b[5].c && !b[6].a && !b[6].b &&
               b[6].c>=b[2].a && generation>=2 && generation<=last_gen &&
               last_gen==b[2].a && b[4].c==3 && !b[7].c) {
                status="PASS: NATIVE VM BACKING LIFETIMES"; rc=0;
            } else status="FAIL / INCOMPLETE: NATIVE VM BACKING LIFETIMES";
        } else if(count) status="INCOHERENT RESPONSE";
    }
    fprintf(f,"Result: %s\n",status);
    if(fclose(f)) return 3;
    printf("%s; report: %s\n",status,name);
    return rc;
}
