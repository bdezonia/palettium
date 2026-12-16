/* SPDX-License-Identifier: Apache-2.0
 * Read-only V86 diagnostic IN on a fixed non-video port, only after
 * the exact native probe handshake. Disposable 86Box only. Never OUT. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include <conio.h>
#include "../windows/win31/vxd/pal_port_protocol.h"

static int query(union REGS *r)
{
    memset(r,0,sizeof(*r));
    r->x.ax=PAL_P_AX; r->x.bx=PAL_P_BX; r->x.cx=PAL_P_CX;
    r->x.dx=PAL_P_DX; r->x.si=PAL_P_VERSION; r->x.di=PAL_P_DI;
    int86(0x2f,r,r);
    return r->x.ax==PAL_P_REPLY && r->x.bx==PAL_P_VERSION;
}
static void report(FILE *f,const char *tag,const union REGS *r)
{
    fprintf(f,"%s AX=%04X BX=%04X flags=%04X generation=%u reads=%u unexpected=%u\n",
            tag,(unsigned)r->x.ax,(unsigned)r->x.bx,(unsigned)r->x.cx,
            (unsigned)r->x.dx,(unsigned)r->x.si,(unsigned)r->x.di);
}
int main(int argc,char **argv)
{
    union REGS a,b;
    FILE *f;
    const char *path=argc==2?argv[1]:"PALPORT.TXT";
    const char *status="NO RESPONSE / WRONG VERSION";
    unsigned i,got,want;
    int rc=2,match=1;
    if(argc>2) { puts("Usage: PALPORT [report.txt]"); return 3; }
    f=fopen(path,"w");
    if(!f) { puts("Cannot create report"); return 3; }
    fputs("Palettium v0245 native isolated port trap (IN only)\n",f);
    memset(&a,0,sizeof(a)); a.x.ax=0x1600; int86(0x2f,&a,&a);
    fprintf(f,"Enhanced detection AX=%04X\n",(unsigned)a.x.ax);
    if(a.h.al!=3 || a.h.ah<10) status="NOT WINDOWS 3.1x ENHANCED MODE";
    else {
        int ready=query(&a);
        report(f,"Before",&a);
        if(ready) {
            rc=1; status="REFUSED: PORT NOT QUALIFIED / NOT LIVE GUEST";
            if(a.x.cx==PAL_P_OK && a.x.dx && !a.x.di &&
               a.x.si<=65535u-PAL_P_READS) {
                for(i=1;i<=PAL_P_READS;++i) {
                    got=(unsigned)inp(PAL_P_PORT)&255u;
                    want=PAL_P_VALUE((unsigned)a.x.dx,(unsigned)a.x.si+i);
                    fprintf(f,"IN %u got=%02X expected=%02X\n",i,got,want);
                    if(got!=want) { match=0; break; } /* stop on first mismatch */
                }
                ready=query(&b); report(f,"After",&b);
                status="FAIL: TRAP RESPONSE / COUNTER";
                if(match && ready && b.x.cx==PAL_P_OK && b.x.dx==a.x.dx &&
                   !b.x.di && b.x.si==(unsigned)a.x.si+PAL_P_READS) {
                    rc=0; status="PASS: NATIVE ISOLATED PORT TRAP";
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
