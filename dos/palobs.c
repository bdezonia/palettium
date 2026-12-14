/* SPDX-License-Identifier: Apache-2.0 */
/* DOS-side reader only. Optional report filename for comparing VM lives. */
#include <stdio.h>
#include <string.h>
#include <dos.h>
#include "../windows/win31/vxd/pal_observe_protocol.h"

typedef struct Bank {
    unsigned ax,bx,epoch,a,b,c;
} Bank;
static void query(unsigned n,Bank *b)
{
    union REGS r;
    memset(&r,0,sizeof(r));
    r.x.ax=PAL_O_AX; r.x.bx=PAL_O_BX; r.x.cx=PAL_O_CX;
    r.x.dx=PAL_O_DX; r.x.si=PAL_O_VERSION; r.x.di=PAL_O_BANK+n;
    int86(0x2f,&r,&r);
    b->ax=r.x.ax; b->bx=r.x.bx; b->epoch=r.x.cx;
    b->a=r.x.dx; b->b=r.x.si; b->c=r.x.di;
}
static unsigned long join(unsigned lo,unsigned hi)
{
    return ((unsigned long)hi<<16)|(unsigned long)lo;
}
static int notes(FILE *f,const Bank *b,unsigned long last)
{
    static const char *const messages[]={
        "Sys_Critical_Init","Device_Init","Init_Complete","Sys_VM_Init",
        "Sys_VM_Terminate","System_Exit","Sys_Critical_Exit","Create_VM",
        "VM_Critical_Init","VM_Init","VM_Terminate","VM_Not_Executable",
        "Destroy_VM","VM_Suspend","VM_Resume","Set_Device_Focus"
    };
    static const char *const stages[]={
        "none","attached","critical","initialized","terminating","stopped"
    };
    unsigned total=b[7].b,stored=b[7].c,previous=0,i;
    unsigned sched=0,refused=0,missed=0;
    int ok=1;
    fprintf(f,"Scheduling notices outside v0234 check=%u\n",b[7].a);
    fprintf(f,"Diagnostic notes total=%u retained=%u\n",total,stored);
    if(stored>PAL_O_NOTE_SLOTS ||
       stored!=(total>PAL_O_NOTE_SLOTS?PAL_O_NOTE_SLOTS:total) ||
       (unsigned long)total!=(unsigned long)b[7].a+b[4].a+b[4].b)
        return 0;
    if(total>stored) fprintf(f,"Earlier notes not retained: %u\n",total-stored);
    for(i=0;i<PAL_O_NOTE_SLOTS;++i) {
        const Bank *a=&b[PAL_O_NOTE_FIRST+2*i],*h=a+1;
        unsigned tag=a->a,msg=tag&0xffu,
                 stage=(tag>>PAL_O_NOTE_STAGE_SHIFT)&7u,
                 reason=(tag>>PAL_O_NOTE_REASON_SHIFT)&3u;
        unsigned long gen=join(a->b,a->c),handle=join(h->a,h->b);
        if(i>=stored) {
            if(tag || gen || handle || h->c) ok=0;
            continue;
        }
        if((tag&0x8000u) || msg>15 || stage>5 || !reason ||
           gen>last || (!!gen!=!!stage) || (gen&&!handle) ||
           (!!(tag&PAL_O_NOTE_SYSTEM)!=(gen==1)) ||
           !h->c || h->c> b[0].epoch || (i&&h->c<=previous))
            ok=0;
        if(reason==PAL_O_NOTE_SCHEDULE &&
           (!gen || (msg!=13 && msg!=14) ||
            (stage==3 && !(msg==13 && (tag&PAL_O_NOTE_SUSPENDED)))))
            ok=0;
        if(reason==PAL_O_NOTE_SCHEDULE) ++sched;
        else if(reason==PAL_O_NOTE_REFUSED) ++refused;
        else if(reason==PAL_O_NOTE_MISSED) ++missed;
        previous=h->c;
        fprintf(f,"Note %u epoch=%u %s msg=%02X (%s) stage=%s suspended=%s%s\n",
                total-stored+i+1,h->c,
                reason==PAL_O_NOTE_SCHEDULE?"SCHEDULING":
                reason==PAL_O_NOTE_REFUSED?"REFUSED":
                reason==PAL_O_NOTE_MISSED?"MISSED":"INVALID",
                msg,msg<16?messages[msg]:"unknown",stage<=5?stages[stage]:"invalid",
                tag&PAL_O_NOTE_SUSPENDED?"yes":"no",
                tag&PAL_O_NOTE_SYSTEM?" system":"");
        fprintf(f,"  handle=%08lX generation=%lu\n",handle,gen);
    }
    if(sched>b[7].a || refused>b[4].b || missed>b[4].a ||
       (total==stored && (sched!=b[7].a || refused!=b[4].b || missed!=b[4].a)))
        ok=0;
    return ok;
}
int main(int argc,char **argv)
{
    Bank b[PAL_O_BANKS];
    union REGS r;
    unsigned count=0,attempt=0,i,flags,consistent=0;
    unsigned long gen,handle,last,seen;
    int result=2,notes_ok;
    const char *status="NO RESPONSE";
    const char *name=argc==2?argv[1]:"PALOBS.TXT";
    FILE *f;
    if(argc>2) { puts("Usage: PALOBS [report.txt]"); return 3; }
    f=fopen(name,"w");
    if(!f) { puts("Cannot create report"); return 3; }
    fputs("Palettium v0235 native VM registry observer\n",f);
    memset(&r,0,sizeof(r));
    r.x.ax=0x1600;
    int86(0x2f,&r,&r);
    fprintf(f,"Windows enhanced-mode detection AX=%04X\n",(unsigned)r.x.ax);
    if(r.h.al!=3 || r.h.ah<10) {
        status="NOT WINDOWS 3.1x ENHANCED MODE";
    } else {
        for(attempt=1;attempt<=3;++attempt) {
            count=0; consistent=1;
            for(i=0;i<PAL_O_BANKS;++i) {
                query(i,&b[i]); ++count;
                if(b[i].ax!=PAL_O_REPLY || b[i].bx!=PAL_O_VERSION) {
                    consistent=0;
                    break;
                }
                if(i && b[i].epoch!=b[0].epoch) consistent=0;
            }
            if(count!=PAL_O_BANKS || b[count-1].ax!=PAL_O_REPLY ||
               b[count-1].bx!=PAL_O_VERSION) {
                status=count==1?"NO RESPONSE":"INCOMPLETE RESPONSE";
                break;
            }
            if(consistent) break;
            status="UNSTABLE EPOCH";
        }
        fprintf(f,"Read attempts: %u\n",attempt>3?3:attempt);
        for(i=0;i<count;++i)
            fprintf(f,"Bank %u AX=%04X BX=%04X CX=%04X DX=%04X SI=%04X DI=%04X\n",
                    i,b[i].ax,b[i].bx,b[i].epoch,b[i].a,b[i].b,b[i].c);
        if(consistent && count==PAL_O_BANKS) {
            flags=b[0].a;
            seen=join(b[0].b,b[0].c);
            gen=join(b[3].a,b[3].b);
            handle=join(b[5].a,b[5].b);
            last=join(b[6].a,b[6].b);
            fprintf(f,"Epoch: %u\nSeen messages: %08lX\n",b[0].epoch,seen);
            fprintf(f,"System initialized: %s\nCurrent initialized guest: %s\n",
                    flags&PAL_O_SYSTEM?"yes":"no",flags&PAL_O_GUEST?"yes":"no");
            fprintf(f,"No video grants: %s\n",flags&PAL_O_NO_GRANTS?"yes":"no");
            fprintf(f,"Guests created=%u initialized=%u stopped=%u destroyed=%u\n",
                    b[1].a,b[1].b,b[1].c,b[2].a);
            fprintf(f,"Normal terminations=%u registered guests=%u\n",b[2].b,b[2].c);
            fprintf(f,"Current handle=%08lX generation=%lu native stage=%u\n",
                    handle,gen,b[3].c);
            fprintf(f,"Last generation=%lu\nSuspends=%u resumes=%u\n",last,b[5].c,b[6].c);
            fprintf(f,"Missed=%u refused=%u unexpected hardware=%u\n",
                    b[4].a,b[4].b,b[4].c);
            notes_ok=notes(f,b,last);
            result=1;
            status="RESPONSE, REGISTRY INCOMPLETE";
            if(!notes_ok || !b[0].epoch || b[0].epoch==0xffffu ||
               (flags&~PAL_O_FLAGS) || (flags&PAL_O_OVERFLOW) ||
               b[1].b>b[1].a || b[1].c>b[1].a ||
               b[2].a>b[1].c || b[2].b>b[1].b ||
               b[1].a-b[2].a!=b[2].c || b[2].c>4 ||
               b[3].c>5 || gen>last ||
               (!!gen!=!!handle) || (!!gen!=!!b[3].c))
                status="RESPONSE, INVALID FIELDS";
            else if((flags&(PAL_O_SYSTEM|PAL_O_GUEST|PAL_O_NO_GRANTS|PAL_O_CLOSING))==
                    (PAL_O_SYSTEM|PAL_O_GUEST|PAL_O_NO_GRANTS) &&
                    (seen&0x038eUL)==0x038eUL && b[1].b && b[2].c &&
                    gen>1 && b[3].c==3 && last==(unsigned long)b[1].a+1 &&
                    !b[4].a && !b[4].b && !b[4].c) {
                status="PASS: CURRENT GUEST REGISTRY";
                result=0;
            }
        }
    }
    fprintf(f,"Result: %s\n",status);
    if(ferror(f)) { fclose(f); puts("Cannot write report"); return 3; }
    if(fclose(f)!=0) { puts("Cannot close report"); return 3; }
    printf("%s - see %s\n",status,name);
    return result;
}
