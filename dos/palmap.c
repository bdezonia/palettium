/* SPDX-License-Identifier: Apache-2.0 */
/* Read only the one exact reserved V86 page returned by the diagnostic. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_map_protocol.h"

static int query(union REGS *r)
{
    memset(r,0,sizeof(*r));
    r->x.ax=PAL_M_AX; r->x.bx=PAL_M_BX; r->x.cx=PAL_M_CX;
    r->x.dx=PAL_M_DX; r->x.si=PAL_M_VERSION; r->x.di=PAL_M_DI;
    int86(0x2f,r,r);
    return r->x.ax==PAL_M_REPLY && r->x.bx==PAL_M_VERSION;
}
static void report(FILE *f,const char *tag,const union REGS *r)
{
    fprintf(f,"%s AX=%04X BX=%04X flags=%04X generation=%u segment=%04X revoked=%u freed=%u\n",
            tag,(unsigned)r->x.ax,(unsigned)r->x.bx,(unsigned)r->x.cx,
            (unsigned)r->x.dx,(unsigned)r->x.si,
            (unsigned)r->x.di&255u,(unsigned)r->x.di>>8);
}
static int eligible(const union REGS *r)
{
    return r->x.cx==PAL_M_OK && r->x.dx && r->x.si>=PAL_M_MIN_SEG &&
           r->x.si<=PAL_M_MAX_SEG && !(r->x.si&255u);
}
int main(int argc,char **argv)
{
    union REGS a,b;
    FILE *f;
    const char *path=argc==2?argv[1]:"PALMAP.TXT";
    const char *status="NO RESPONSE / WRONG VERSION";
    unsigned i,got,want;
    int rc=2,match=1;
    if(argc>2) { puts("Usage: PALMAP [report.txt]"); return 3; }
    f=fopen(path,"w");
    if(!f) { puts("Cannot create report"); return 3; }
    fputs("Palettium v0246 native isolated V86 page map (read only)\n",f);
    memset(&a,0,sizeof(a)); a.x.ax=0x1600; int86(0x2f,&a,&a);
    fprintf(f,"Enhanced detection AX=%04X\n",(unsigned)a.x.ax);
    if(a.h.al!=3 || a.h.ah<10) status="NOT WINDOWS 3.1x ENHANCED MODE";
    else {
        int ready=query(&a);
        report(f,"Before",&a);
        if(ready) {
            rc=1; status="REFUSED: MAPPING NOT QUALIFIED / NOT LIVE GUEST";
            if(eligible(&a)) {
                const volatile unsigned char __far *data=MK_FP(a.x.si,0);
                for(i=0;i<PAL_M_BYTES;++i) {
                    got=data[i]; want=PAL_M_VALUE((unsigned)a.x.dx,i);
                    if(got!=want) {
                        fprintf(f,"Mismatch at offset=%04X got=%02X expected=%02X\n",i,got,want);
                        match=0; break;
                    }
                }
                fprintf(f,"Matched bytes=%u / %u\n",i,PAL_M_BYTES);
                ready=query(&b); report(f,"After",&b);
                status="FAIL: PAGE CONTENTS / MAPPING STATE";
                if(match && ready && eligible(&b) && b.x.dx==a.x.dx &&
                   b.x.si==a.x.si && b.x.di==a.x.di) {
                    rc=0; status="PASS: NATIVE ISOLATED V86 PAGE MAP";
                }
            }
        }
    }
    fprintf(f,"Result: %s\n",status);
    if(ferror(f)) { fclose(f); return 3; }
    if(fclose(f)) return 3;
    printf("%s - see %s\n",status,path);
    return rc;
}
