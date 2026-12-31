/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_ret_protocol.h"
extern unsigned long __cdecl pal_ret_run(void);

static int query(unsigned cmd,union REGS *r)
{
    memset(r,0,sizeof(*r));
    r->x.ax=PAL_R_AX; r->x.bx=PAL_R_BX; r->x.cx=PAL_R_CX;
    r->x.dx=cmd; r->x.si=PAL_R_VERSION; r->x.di=PAL_R_DI;
    int86(0x2f,r,r);
    return r->x.ax==PAL_R_REPLY && r->x.bx==PAL_R_VERSION;
}
static void report(FILE *f,const char *tag,const union REGS *r)
{
    fprintf(f,"%s AX=%04X BX=%04X state=%u reason=%u retired=%u first_flags_hi=%04X last_flags_hi_low=%02X faults=%u\n",
            tag,(unsigned)r->x.ax,(unsigned)r->x.bx,(unsigned)r->x.cx,
            (unsigned)r->x.dx&255u,(unsigned)r->x.dx>>8,(unsigned)r->x.si,
            (unsigned)r->x.di&255u,(unsigned)r->x.di>>8);
}
static void reservation_report(FILE *f)
{
    union REGS r;
    static const char *labels[]={
        "pending","eligible","not current system VM",
        "global query failed","early global claim set",
        "system query failed","system claim set","PTE query failed",
        "legacy writable PTE","legacy foreign PTE","assignment refused cleanly",
        "early reservation missing","late global claim lost",
        "late system claim lost","guest claim not proven"
    };
    if(query(PAL_R_DIAG,&r)) {
        unsigned detail=(unsigned)r.x.cx;
        fprintf(f,"Reservation detail=%u (%s) observed=%04X system_D0_PTE=%04X%04X\n",
                detail,detail<sizeof(labels)/sizeof(labels[0])?labels[detail]:"unknown",
                (unsigned)r.x.dx,(unsigned)r.x.di,(unsigned)r.x.si);
    }
    if(query(PAL_R_CLAIMS,&r))
        fprintf(f,"Device_Init global_C0_DF=%04X%04X system_C0_DF=%04X%04X\n",
                (unsigned)r.x.dx,(unsigned)r.x.cx,(unsigned)r.x.di,(unsigned)r.x.si);
    if(query(PAL_R_EARLY,&r))
        fprintf(f,"Critical_Init pre_C0_DF=%04X%04X post_C0_DF=%04X%04X\n",
                (unsigned)r.x.dx,(unsigned)r.x.cx,(unsigned)r.x.di,(unsigned)r.x.si);
}

static void allocation_report(FILE *f)
{
    union REGS r;
    static const char *labels[]={
        "pending","eligible","no handle","NUL handle","no address",
        "page count","address mismatch","linear range/alignment",
        "PTE query","PTE access","physical frame"
    };
    if(query(PAL_R_AINFO,&r)) {
        unsigned detail=(unsigned)r.x.cx;
        fprintf(f,"Allocation detail=%u (%s) pages_low=%04X PTE=%04X%04X\n",
                detail,detail<sizeof(labels)/sizeof(labels[0])?labels[detail]:"unknown",
                (unsigned)r.x.dx,(unsigned)r.x.di,(unsigned)r.x.si);
    }
    if(query(PAL_R_AADDR,&r))
        fprintf(f,"Allocation linear=%04X%04X info_linear=%04X%04X\n",
                (unsigned)r.x.dx,(unsigned)r.x.cx,(unsigned)r.x.di,(unsigned)r.x.si);
}
static void client_report(FILE *f)
{
    union REGS r;
    static const char *labels[]={
        "pending","eligible","current VM","high alias","frame address",
        "callback mismatch","frame changed","first PTE","last PTE",
        "CS mismatch","flags"
    };
    if(query(PAL_R_CINFO,&r)) {
        unsigned detail=(unsigned)r.x.cx;
        fprintf(f,"Client detail=%u (%s) ARM stage=%u callback=%04X%04X\n",
                detail,detail<sizeof(labels)/sizeof(labels[0])?labels[detail]:"unknown",
                (unsigned)r.x.dx,(unsigned)r.x.di,(unsigned)r.x.si);
    }
    if(query(PAL_R_CADDR,&r))
        fprintf(f,"Client VMCB_frame=%04X%04X high=%04X%04X\n",
                (unsigned)r.x.dx,(unsigned)r.x.cx,(unsigned)r.x.di,(unsigned)r.x.si);
    if(query(PAL_R_CPTE,&r))
        fprintf(f,"Client PTE first=%04X%04X last=%04X%04X\n",
                (unsigned)r.x.dx,(unsigned)r.x.cx,(unsigned)r.x.di,(unsigned)r.x.si);
    if(query(PAL_R_CCODE,&r))
        fprintf(f,"ARM code=%04X%04X PFN=%04X%04X\n",
                (unsigned)r.x.dx,(unsigned)r.x.cx,(unsigned)r.x.di,(unsigned)r.x.si);
}

static int context_report(FILE *f)
{
    static const char *name[4]={"ARM","WRITE","READ","FINISH"};
    unsigned i;
    unsigned long tick,previous=0,cb,reentry;
    int ok=1;
    union REGS r;
    for(i=0;i<4u;++i) {
        if(!query(PAL_R_CONTEXT+2u*i,&r)) return 0;
        cb=((unsigned long)r.x.dx<<16)|r.x.cx;
        tick=((unsigned long)r.x.di<<16)|r.x.si;
        if(!query(PAL_R_CONTEXT+2u*i+1u,&r)) return 0;
        reentry=((unsigned long)r.x.dx<<16)|r.x.cx;
        if(r.x.di!=1u) {
            fprintf(f,"%s unavailable\n",name[i]); ok=0; continue;
        }
        fprintf(f,"%s CB0=%08lX ms=%08lX reentry=%lu debugger=%u\n",
                name[i],cb,tick,reentry,(unsigned)r.x.si);
        if(cb==0xffffffffUL || reentry || r.x.si ||
           (i && ((tick-previous)&0xffffffffUL)>0x7fffffffUL)) ok=0;
        previous=tick;
    }
    return ok;
}
static int cycles(FILE *f)
{
    union REGS r;
    volatile unsigned char __far *page;
    unsigned n,i;
    unsigned long result;
    if(!query(PAL_R_DIRECT,&r) || r.x.cx!=PAL_R_WAIT || r.x.dx || r.x.si!=2)
        return 0;
    for(n=1;n<=2;++n) {
        fprintf(f,"Cycle %u closed, requesting fault retry\n",n);
        if(fflush(f)) return 0;
        result=pal_ret_run();
        fprintf(f,"Cycle %u retry DX:AX=%08lX\n",n,result);
        if(result!=0x12365a7bUL) return 0;
        page=(volatile unsigned char __far *)MK_FP(PAL_R_SEG,0);
        if(n==2) {
            for(i=0;i<4096u;++i)
                if(page[i]!=(i==PAL_R_OFFSET?0x5au:PAL_R_PATTERN(i,1u))) {
                    fprintf(f,"Remap mismatch offset=%04X\n",i); return 0;
                }
            fputs("Prior page retained across remap\n",f);
        }
        for(i=0;i<4096u;++i) page[i]=(unsigned char)PAL_R_PATTERN(i,n);
        for(i=0;i<4096u;++i)
            if(page[i]!=PAL_R_PATTERN(i,n)) {
                fprintf(f,"Readback mismatch offset=%04X\n",i); return 0;
            }
        if(!query(PAL_R_CHECK,&r)) return 0;
        fprintf(f,"Cycle %u state=%u completed=%u faults=%u bad_offset_plus_one=%u\n",
                n,(unsigned)r.x.cx,(unsigned)r.x.dx,(unsigned)r.x.si,(unsigned)r.x.di);
        if(r.x.cx!=(n==1?PAL_R_WAIT:PAL_R_DONE) || r.x.dx!=n ||
           r.x.si!=n+2u || r.x.di) return 0;
    }
    return 1;
}

static int teardown(const char *path)
{
    union REGS r;
    FILE *f;
    char line[96];
    int ok;
    f=fopen(path,"r");
    if(!f) return 3;
    ok=fgets(line,sizeof(line),f)!=NULL && strstr(line,"Palettium v0347 ")==line;
    fclose(f);
    if(!ok || !query(PAL_R_END,&r)) { puts("Missing v0347 report or VxD"); return 2; }
    f=fopen(path,"a");
    if(!f) return 3;
    fprintf(f,"Teardown state=%u completed=%u faults=%u detach=%u\n",
            (unsigned)r.x.cx,(unsigned)r.x.dx,(unsigned)r.x.si,(unsigned)r.x.di);
    ok=r.x.cx==PAL_R_DONE && r.x.dx==2 && r.x.si==4 && r.x.di==3;
    fprintf(f,"Teardown: %s\n",ok?"PASS: NUL mapped, closed and RAM freed":"INCOMPLETE");
    if(ferror(f)) { fclose(f); return 3; }
    if(fclose(f)) return 3;
    puts(ok?"PASS: MAPPING AND TEARDOWN":"INCOMPLETE: SEND PALRET.TXT");
    return ok?0:1;
}
int main(int argc,char **argv)
{
    union REGS r;
    unsigned long result;
    FILE *f;
    const char *path=argc==2?argv[1]:"PALRET.TXT";
    const char *status="NO RESPONSE / NOT ENHANCED MODE";
    unsigned probe_state;
    int rc=2,ready;
    if(argc>=2 && (!strcmp(argv[1],"/END") || !strcmp(argv[1],"/end")))
        return argc>3?3:teardown(argc==3?argv[2]:"PALRET.TXT");
    if(argc>2) { puts("Usage: PALRET [/END] [report.txt]"); return 3; }
    f=fopen(path,"w");
    if(!f) { puts("Cannot create report"); return 3; }
    fputs("Palettium v0347 isolated V86 mapping test\n",f);
    memset(&r,0,sizeof(r)); r.x.ax=0x1600; int86(0x2f,&r,&r);
    fprintf(f,"Enhanced detection AX=%04X\n",(unsigned)r.x.ax);
    if(r.h.al==3 && r.h.ah>=10) {
        ready=query(PAL_R_QUERY,&r); report(f,"Before",&r);
        status="REFUSED: DIAGNOSTIC NOT READY";
        probe_state=(unsigned)r.x.cx;
        if(ready) { reservation_report(f); allocation_report(f); }
        if(ready && probe_state==PAL_R_READY) {
            /* Flush the before record even if the native test stops VM. */
            fflush(f);
            result=pal_ret_run();
            fprintf(f,"Client DX:AX=%08lX expected=%04X%04X\n",result,
                    PAL_R_EXPECT_DX,PAL_R_EXPECT_AX);
            ready=query(PAL_R_FINISH,&r); report(f,"After",&r);
            status="FAIL/REFUSED: RETIREMENT NOT QUALIFIED"; rc=1;
            if(ready && r.x.cx==PAL_R_PASS && r.x.dx==0x0200u &&
               (r.x.di>>8)==2u && result==0x12365a7bUL) {
                status="PASS: NATIVE V86 BYTE MOV RETIREMENT"; rc=0;
            }
            if(query(PAL_R_FLAGS,&r))
                fprintf(f,"Fault flags first=%04X%04X last=%04X%04X\n",
                        (unsigned)r.x.dx,(unsigned)r.x.cx,
                        (unsigned)r.x.di,(unsigned)r.x.si);
            client_report(f);
            if(!context_report(f) && !rc) {
                status="INCOMPLETE: CHECK V86 CONTEXT REPORT"; rc=1;
            }
            if(!rc) {
                if(cycles(f)) status="PASS: TWO RAM CYCLES - EXIT AND RUN PALRET /END";
                else { status="INCOMPLETE: RAM MAPPING"; rc=1; }
            }
        }
    }
    fprintf(f,"Result: %s\n",status);
    if(ferror(f)) { fclose(f); return 3; }
    if(fclose(f)) return 3;
    printf("%s - see %s\n",status,path);
    return rc;
}
