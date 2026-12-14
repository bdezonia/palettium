/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_observe_query.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static PAL_ObserveQuery q;
static void control(unsigned msg,unsigned long h,unsigned long ref)
{
    int expected=msg==PAL_VM_DEVICE_INIT && !q.install_requested?
                 PAL_Q_INSTALL:PAL_Q_OK;
    assert(pal_observe_query_control(&q,msg,h,ref)==expected);
}
static PAL_QueryFrame frame(unsigned bank)
{
    PAL_QueryFrame f;
    f.eax=0xaaaa0000UL|PAL_O_AX;
    f.ebx=0xbbbb0000UL|PAL_O_BX;
    f.ecx=0xcccc0000UL|PAL_O_CX;
    f.edx=0xdddd0000UL|PAL_O_DX;
    f.esi=0xeeee0000UL|PAL_O_VERSION;
    f.edi=0xffff0000UL|bank;
    f.ebp=0x12345678UL; f.reserved=0x9abcdef0UL;
    return f;
}
static PAL_QueryFrame read_bank(unsigned bank,unsigned long h)
{
    PAL_QueryFrame f=frame(PAL_O_BANK+bank);
    assert(pal_observe_query_reply(&q,h,&f));
    assert(f.eax==(0xaaaa0000UL|PAL_O_REPLY));
    assert(f.ebx==(0xbbbb0000UL|PAL_O_VERSION));
    assert(f.ecx==(0xcccc0000UL|q.epoch));
    assert((f.edx&0xffff0000UL)==0xdddd0000UL &&
           (f.esi&0xffff0000UL)==0xeeee0000UL &&
           (f.edi&0xffff0000UL)==0xffff0000UL);
    assert(f.ebp==0x12345678UL && f.reserved==0x9abcdef0UL);
    return f;
}
static void guest(unsigned long h)
{
    control(PAL_VM_CREATE,h,0);
    control(PAL_VM_CRITICAL_INIT,h,0);
    control(PAL_VM_INIT,h,0);
}
#define LO(x) ((x)&0xffffUL)
static void note_test(void)
{
    PAL_QueryFrame f;
    unsigned i;
    unsigned long first_epoch;
    memset(&q,0,sizeof(q));
    control(1,1,1); control(2,0,0); control(3,1,0);
    control(7,0x12345678UL,0);
    control(13,0x12345678UL,0);
    first_epoch=q.epoch;
    control(8,0x12345678UL,0);
    control(14,0x12345678UL,0);
    control(9,0x12345678UL,0);
    f=read_bank(7,0x12345678UL);
    assert(LO(f.edx)==2 && LO(f.esi)==2 && LO(f.edi)==2);
    f=read_bank(8,0x12345678UL);
    assert(LO(f.edx)==(13|(PAL_OBS_ATTACHED<<PAL_O_NOTE_STAGE_SHIFT)|
                       (PAL_O_NOTE_SCHEDULE<<PAL_O_NOTE_REASON_SHIFT)));
    assert(LO(f.esi)==2 && LO(f.edi)==0);
    f=read_bank(9,0x12345678UL);
    assert(LO(f.edx)==0x5678 && LO(f.esi)==0x1234 && LO(f.edi)==first_epoch);
    f=read_bank(10,0x12345678UL);
    assert(LO(f.edx)==(14|(PAL_OBS_CRITICAL<<PAL_O_NOTE_STAGE_SHIFT)|
          PAL_O_NOTE_SUSPENDED|(PAL_O_NOTE_SCHEDULE<<PAL_O_NOTE_REASON_SHIFT)));
    f=read_bank(12,0x12345678UL);
    assert(!LO(f.edx) && !LO(f.esi) && !LO(f.edi));
    control(9,0x12345678UL,0); /* true structural refusal */
    control(14,0x87654321UL,0); /* unknown handle */
    f=read_bank(12,0x12345678UL);
    assert(LO(f.edx)==(9|(PAL_OBS_INITIALIZED<<PAL_O_NOTE_STAGE_SHIFT)|
                       (PAL_O_NOTE_REFUSED<<PAL_O_NOTE_REASON_SHIFT)));
    f=read_bank(14,0x12345678UL);
    assert(LO(f.edx)==(14|(PAL_O_NOTE_MISSED<<PAL_O_NOTE_REASON_SHIFT)) &&
           !LO(f.esi) && !LO(f.edi));
    f=read_bank(15,0x12345678UL);
    assert(LO(f.edx)==0x4321 && LO(f.esi)==0x8765);
    control(10,0x12345678UL,0);
    control(13,0x12345678UL,0);
    control(11,0x12345678UL,0);
    control(14,0x12345678UL,0);
    assert(pal_vm_observe_find(&q.obs,0x12345678UL)->stage==PAL_OBS_STOPPED);
    control(12,0x12345678UL,0);
    guest(3);
    /* Repeated duplicate scheduling observations wrap the note ring.
     * Every entry retains the generation it actually referred to. */
    control(13,3,0);
    for(i=0;i<9;++i) control(13,3,0);
    f=read_bank(7,3);
    assert(LO(f.edx)==13 && LO(f.esi)==15 && LO(f.edi)==8);
    for(i=0;i<PAL_O_NOTE_SLOTS;++i) {
        f=read_bank(PAL_O_NOTE_FIRST+2*i,3);
        assert(LO(f.edx)==(13|(PAL_OBS_INITIALIZED<<PAL_O_NOTE_STAGE_SHIFT)|
               PAL_O_NOTE_SUSPENDED|(PAL_O_NOTE_SCHEDULE<<PAL_O_NOTE_REASON_SHIFT)));
        assert(LO(f.esi)==3);
        f=read_bank(PAL_O_NOTE_FIRST+2*i+1,3);
        assert(LO(f.edx)==3 && !LO(f.esi) &&
               LO(f.edi)==q.epoch-PAL_O_NOTE_SLOTS+i+1);
    }
    puts("PASS: exact scheduling/refusal/miss tags, pre-event stage, generations and chronological ring wrap");
}
int main(void)
{
    PAL_QueryFrame f,before;
    unsigned i;
    unsigned long epoch;
    unsigned long *word;
    memset(&q,0,sizeof(q));
    f=frame(PAL_O_BANK); before=f;
    assert(!pal_observe_query_reply(&q,2,&f) && !memcmp(&f,&before,sizeof(f)));
    control(PAL_VM_SYS_CRITICAL_INIT,0,0);
    control(PAL_VM_DEVICE_INIT,1,1);
    control(PAL_VM_INIT_COMPLETE,0,0);
    control(PAL_VM_SYS_VM_INIT,1,0);
    guest(0x12345678UL);
    guest(3);
    epoch=q.epoch;
    f=read_bank(0,0x12345678UL);
    assert(LO(f.edx)==7 && LO(f.esi)==0x038f);
    f=read_bank(1,3); assert(LO(f.edx)==2 && LO(f.esi)==2 && LO(f.edi)==0);
    f=read_bank(2,3); assert(LO(f.edx)==0 && LO(f.edi)==2);
    f=read_bank(3,0x12345678UL); assert(LO(f.edx)==2 && LO(f.esi)==0 && LO(f.edi)==3);
    f=read_bank(3,3); assert(LO(f.edx)==3);
    f=read_bank(5,0x12345678UL); assert(LO(f.edx)==0x5678 && LO(f.esi)==0x1234);
    f=read_bank(6,3); assert(LO(f.edx)==3);
    assert(epoch==q.epoch);
    /* Mutate every signature component including an invalid bank. */
    for(i=0;i<6;++i) {
        f=frame(PAL_O_BANK);
        word=i==0?&f.eax:i==1?&f.ebx:i==2?&f.ecx:i==3?&f.edx:i==4?&f.esi:&f.edi;
        *word^=0x0100UL; before=f;
        assert(!pal_observe_query_reply(&q,3,&f) && !memcmp(&f,&before,sizeof(f)));
    }
    f=frame(PAL_O_BANK+PAL_O_BANKS); before=f;
    assert(!pal_observe_query_reply(&q,3,&f) && !memcmp(&f,&before,sizeof(f)));
    control(PAL_VM_SET_DEVICE_FOCUS,3,0);
    assert(q.epoch>epoch); epoch=q.epoch;
    control(PAL_VM_SET_DEVICE_FOCUS,3,0); assert(q.epoch==epoch);
    control(PAL_VM_TERMINATE,0x12345678UL,0);
    control(PAL_VM_NOT_EXECUTABLE,0x12345678UL,0);
    control(PAL_VM_DESTROY,0x12345678UL,0);
    assert(q.epoch>epoch);
    f=read_bank(2,3); assert(LO(f.edx)==1 && LO(f.edi)==1);
    f=read_bank(3,0x12345678UL); assert(!LO(f.edx) && !LO(f.esi) && !LO(f.edi));
    guest(0x12345678UL);
    f=read_bank(3,0x12345678UL); assert(LO(f.edx)==4);
    f=read_bank(4,3); assert(!LO(f.edx) && !LO(f.esi) && !LO(f.edi));
    q.epoch=0xfffeu;
    control(PAL_VM_RESUME,3,0);
    control(PAL_VM_RESUME,3,0);
    f=read_bank(0,3); assert(LO(f.edx)&PAL_O_OVERFLOW);
    q.epoch=1; q.obs.created=0x10000UL;
    f=read_bank(0,3); assert(LO(f.edx)&PAL_O_OVERFLOW);
    f=read_bank(1,3); assert(LO(f.edx)==0xffff);
    memset(&q,0,sizeof(q));
    assert(pal_observe_query_control(&q,1,1,2)==PAL_Q_INSTALL);
    assert(pal_observe_query_control(&q,1,1,2)==PAL_Q_OK);
    assert(pal_observe_query_control(&q,7,2,0)==PAL_Q_OK);
    f=read_bank(4,2); assert(LO(f.esi)>=2);
    puts("PASS: versioned banks, strict chain, full generations, coherent epoch and observational failures");
    note_test();
    return 0;
}
