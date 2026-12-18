/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_ret_probe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define SYS 1UL
#define VM 2UL
#define HIGH 0x200000UL
#define FRAME 0x500000UL
#define CODE 0x20100UL
#define BACK 0x600000UL
#define BPF 0x1ab000UL
#define CPF 0x2cd000UL
#define NUL 3UL
#define BLOCK 4UL

static unsigned char frame[0x48],back[4096],code[13];
static const unsigned char program[]={0x26,0xc6,0x06,0x21,0,0x5a,0x42,
                                     0x26,0x8a,0x26,0x21,0,0x42};
static unsigned long current,access,mapping,client_address;
static unsigned assigned,conflict,hook,allocs,free_count,closes,maps,stores,reads;
static unsigned late_global_lost,late_system_lost,late_conflict,guest_lost,fail_guest,fail_global,fail_system,fail_pte,fail_assigned,assign_partial;
static unsigned vm_services,queries,pte_queries,current_queries;
static unsigned silent_global,silent_pte,silent_readback,silent_guest;
static unsigned long init_pte;
static unsigned bad_code_alias,bad_close,bad_map,bad_store,bad_nul;
static unsigned long last_store;
static PAL_RetProbe p;
static PAL_QueryFrame q;

static void raw32(unsigned offset,unsigned long v)
{
    unsigned i;
    for(i=0;i<4;++i) frame[offset+i]=(rg_u8)(v>>(i*8u));
}
static unsigned long rawget(unsigned offset)
{
    unsigned i; unsigned long v=0;
    for(i=0;i<4;++i) v|=(unsigned long)frame[offset+i]<<(i*8u);
    return v;
}
int pal_ret_native_query(unsigned long vm,unsigned long *bits)
{
    assert(!vm || (vm_services && (vm==SYS || vm==VM))); ++queries;
    if((!vm && fail_global) || (vm==SYS && fail_system) ||
       (vm==VM && fail_guest)) return 0;
    if((!vm && (silent_global || (assigned && silent_readback))) ||
       (vm==VM && silent_guest)) return 1;
    memset(bits,0,9*sizeof(*bits));
    if((assigned && !((vm_services && !vm && late_global_lost) ||
                      (vm==SYS && late_system_lost) || (vm==VM && guest_lost))) ||
       conflict || (vm_services && late_conflict && vm!=VM)) bits[6]=0x10000UL;
    return 1;
}
int pal_ret_native_assign(void) {
    assert(!vm_services && !assigned && !conflict);
    if(fail_assigned) { if(assign_partial) assigned=1; return 0; }
    assigned=1; return 1;
}
int pal_ret_native_hook(void) { assert(vm_services && assigned && !hook); hook=1; return 1; }
unsigned long pal_ret_native_current(void) {
    assert(vm_services); ++current_queries; return current;
}
int pal_ret_native_pte(unsigned long a,unsigned long *v)
{
    assert(vm_services); ++pte_queries;
    if(a==PAL_R_LINEAR && current==SYS) {
        if(fail_pte) return 0;
        if(silent_pte) return 1;
        *v=init_pte;
    } else if(a>=FRAME && a<FRAME+0x1000UL) *v=0xfa000UL|3UL;
    else if(a>=BACK && a<BACK+0x1000UL) *v=BPF|3UL;
    else if(a>=CODE-0x100UL && a<CODE+0xf00UL) *v=CPF|7UL;
    else if(a>=HIGH+CODE-0x100UL && a<HIGH+CODE+0xf00UL)
        *v=(bad_code_alias?0xcb000UL:CPF)|7UL;
    else if(a==PAL_R_LINEAR || a==HIGH+PAL_R_LINEAR)
        *v=(mapping==BLOCK?BPF:0xee000UL)|access;
    else return 0;
    return 1;
}
unsigned long pal_ret_native_client(unsigned long vm,unsigned long *high)
{
    assert(vm==current); *high=HIGH; return client_address;
}
int pal_ret_native_map(unsigned long block,unsigned long vm)
{
    assert(vm==VM && (block==BLOCK || block==NUL)); ++maps;
    if(bad_map || (block==NUL && bad_nul)) return 0;
    mapping=block; access=7; return 1;
}
int pal_ret_native_close(unsigned long vm)
{
    assert(vm==VM && mapping==BLOCK); ++closes;
    access=bad_close?1:0; return 1;
}
unsigned long pal_ret_native_nul(void) { return NUL; }
unsigned long pal_ret_native_frame_address(PAL_QueryFrame *f)
{
    assert(f==&q); return FRAME;
}
rg_u8 pal_ret_native_read(unsigned long a)
{
    ++reads;
    if(a>=FRAME && a<FRAME+sizeof(frame)) return frame[a-FRAME];
    if(a>=HIGH+CODE && a<HIGH+CODE+sizeof(code)) return code[a-HIGH-CODE];
    if(a>=BACK && a<BACK+sizeof(back)) return back[a-BACK];
    assert(0); return 0;
}
void pal_ret_native_write(unsigned long a,rg_u8 v)
{
    assert(a==BACK+PAL_R_OFFSET); back[a-BACK]=v;
}
void pal_ret_native_write32(unsigned long a,unsigned long v)
{
    assert(a==FRAME+0x1cUL || a==FRAME+0x24UL || a==FRAME+0x2cUL);
    ++stores; last_store=a;
    if(!bad_store) raw32((unsigned)(a-FRAME),v);
}
unsigned long pal_mem_native_allocate(void *cookie,unsigned long n,rg_u8 **out)
{
    assert(!cookie && n==1 && !allocs);
    ++allocs; *out=(rg_u8 *)BACK; return BLOCK;
}
unsigned long pal_mem_native_info(void *cookie,unsigned long block,rg_u8 **out)
{
    assert(!cookie && block==BLOCK); *out=(rg_u8 *)BACK; return 1;
}
int pal_mem_native_free(void *cookie,unsigned long block)
{
    assert(!cookie && block==BLOCK && mapping!=BLOCK);
    ++free_count; return 1;
}

static void reset(void)
{
    memset(&p,0,sizeof(p)); memset(&q,0,sizeof(q)); memset(frame,0xa5,sizeof(frame));
    memset(back,0,sizeof(back)); memcpy(code,program,sizeof(code));
    assigned=hook=conflict=allocs=free_count=closes=maps=stores=reads=0;
    bad_code_alias=bad_close=bad_map=bad_store=bad_nul=0;
    late_global_lost=late_system_lost=late_conflict=guest_lost=fail_guest=0;
    fail_global=fail_system=fail_pte=fail_assigned=assign_partial=0;
    vm_services=queries=pte_queries=current_queries=0;
    silent_global=silent_pte=silent_readback=silent_guest=0;
    init_pte=0; current=SYS; mapping=0; access=0; client_address=FRAME; last_store=0;
    raw32(0x28,0x2000); raw32(0x24,0x80); raw32(0x2c,0x20202);
    raw32(0x38,PAL_R_SEG);
}
static void setup(void)
{
    reset();
    /* Early global acquisition only. No valid VM yet. */
    current=0;
    assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_OK && p.reserved);
    assert(p.observed==0x0d81u && queries==2 && !pte_queries && !current_queries);
    current=SYS;
    vm_services=1;
    assert(pal_ret_control(&p,PAL_VM_DEVICE_INIT,SYS,SYS)==PAL_Q_INSTALL && p.hooked && p.reserved);
    assert(p.observed==0xfffu && p.preflight==PAL_R_PF_OK);
    assert(pal_ret_control(&p,PAL_VM_CREATE,VM,0)==PAL_Q_OK && allocs==1);
    assert(pal_ret_control(&p,PAL_VM_INIT,VM,0)==PAL_Q_OK && p.state==PAL_R_READY);
    current=VM;
}
static unsigned issue(unsigned cmd)
{
    memset(&q,0,sizeof(q)); q.eax=PAL_R_AX; q.ebx=PAL_R_BX; q.ecx=PAL_R_CX; q.edx=cmd;
    q.esi=cmd==PAL_R_ARM?0x100:PAL_R_VERSION;
    q.edi=cmd==PAL_R_ARM?0x2000:PAL_R_DI;
    assert(pal_ret_reply(&p,current,&q));
    assert(q.eax==PAL_R_REPLY && q.ebx==PAL_R_VERSION);
    return (unsigned)q.ecx;
}
static void at_fault(unsigned step)
{
    raw32(0x24,0x100u+(step?7u:0u));
    raw32(0x1c,0x1234127bUL);
    raw32(0x14,0x98761234UL+step);
}
static void retire_success(void)
{
    unsigned char expected[sizeof(frame)];
    setup();
    assert(issue(PAL_R_QUERY)==PAL_R_READY && !maps);
    assert(issue(PAL_R_ARM)==PAL_R_ARMED && closes==1 && maps==1 && !access);
    at_fault(0);
    memcpy(expected,frame,sizeof(frame)); expected[0x24]=6; /* 0106 */
    assert(pal_ret_fault(&p,PAL_R_PAGE,VM) && p.steps==1 && p.value==0x5a);
    assert(!memcmp(expected,frame,sizeof(frame)) && stores==1 && !access && maps==1);
    at_fault(1);
    memcpy(expected,frame,sizeof(frame)); expected[0x24]=12; expected[0x1d]=0x5a;
    assert(pal_ret_fault(&p,PAL_R_PAGE,VM) && p.steps==2 && p.faults==2);
    assert(!memcmp(expected,frame,sizeof(frame)) && stores==3 && last_store==FRAME+0x24);
    assert(!access && back[PAL_R_OFFSET]==0x39 && maps==1);
    assert(issue(PAL_R_FINISH)==PAL_R_PASS && maps==2 && access==7);
    assert(q.edx==0x200 && (q.edi>>8)==2);
    assert(issue(PAL_R_FLAGS)==0x202 && q.edx==2 && q.esi==0x202 && q.edi==2);
    assert(issue(PAL_R_ARM)==PAL_R_REFUSED && maps==2);
    assert(pal_ret_control(&p,PAL_VM_NOT_EXECUTABLE,VM,0)==PAL_Q_OK && mapping==NUL && !p.mapped);
    assert(pal_ret_control(&p,PAL_VM_DESTROY,VM,0)==PAL_Q_OK && free_count==1);
    assert(pal_ret_control(&p,PAL_VM_CREATE,3,0)==PAL_Q_OK && allocs==1);
    puts("PASS: one-shot D0 reservation, exact frame/byte MOV retirement, closed aliases, sentinel evidence, fallback unchanged, revoke and free");
}
static void refusals(void)
{
    unsigned char saved[sizeof(frame)];
    reset(); conflict=1;
    assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_OK && !assigned);
    vm_services=1;
    assert(pal_ret_control(&p,PAL_VM_DEVICE_INIT,SYS,SYS)==PAL_Q_INSTALL && !hook);
    assert(issue(PAL_R_QUERY)==PAL_R_UNAVAILABLE && !maps);
    assert(issue(PAL_R_DIAG)==PAL_R_PF_GLOBAL_CLAIM && q.edx==0x47fu);
    assert(issue(PAL_R_CLAIMS)==0 && q.edx==1 && q.esi==0 && q.edi==1);
    setup(); bad_code_alias=1;
    assert(issue(PAL_R_ARM)==PAL_R_REFUSED && !maps && p.reason==PAL_R_REASON_CODE);
    setup(); code[5]^=1;
    assert(issue(PAL_R_ARM)==PAL_R_REFUSED && !maps);
    setup(); client_address=FRAME+4;
    assert(issue(PAL_R_ARM)==PAL_R_REFUSED && !maps && p.reason==PAL_R_REASON_CLIENT);
    setup(); bad_close=1;
    assert(issue(PAL_R_ARM)==PAL_R_REFUSED && maps==2 && closes==1 && access==7);
    setup();
    assert(issue(PAL_R_ARM)==PAL_R_ARMED);
    at_fault(0); raw32(0x2c,0x30202UL); memcpy(saved,frame,sizeof(frame));
    saved[0x24]=6; saved[0x2e]=2;
    assert(pal_ret_fault(&p,PAL_R_PAGE,VM) && p.steps==1);
    assert(stores==2 && !memcmp(saved,frame,sizeof(frame)) && p.first_flags==0x30202UL && !access);
    at_fault(1); raw32(0x2c,0x30202UL); memcpy(saved,frame,sizeof(frame));
    saved[0x24]=12; saved[0x2e]=2; saved[0x1d]=0x5a;
    assert(pal_ret_fault(&p,PAL_R_PAGE,VM) && p.steps==2);
    assert(stores==5 && !memcmp(saved,frame,sizeof(frame)) && p.last_flags==0x30202UL && !access);
    assert(issue(PAL_R_FINISH)==PAL_R_PASS);
    setup(); assert(issue(PAL_R_ARM)==PAL_R_ARMED);
    at_fault(0); raw32(0x2c,0x20302UL); memcpy(saved,frame,sizeof(frame));
    assert(pal_ret_fault(&p,PAL_R_PAGE,VM) && p.reason==PAL_R_REASON_DECODE);
    assert(!p.steps && !stores && !memcmp(saved,frame,sizeof(frame)) && p.first_flags==0x20302UL && access==7);
    setup(); assert(issue(PAL_R_ARM)==PAL_R_ARMED);
    at_fault(0); memcpy(saved,frame,sizeof(frame));
    assert(!pal_ret_fault(&p,PAL_R_PAGE+1,VM) && !pal_ret_fault(&p,PAL_R_PAGE,VM+1));
    assert(!p.faults && !stores && !memcmp(saved,frame,sizeof(frame)));
    raw32(0x14,0x1235UL);
    assert(!pal_ret_fault(&p,PAL_R_PAGE,VM) && p.reason==PAL_R_REASON_EVENT && !stores && !access);
    setup(); assert(issue(PAL_R_ARM)==PAL_R_ARMED);
    at_fault(0); bad_store=1;
    assert(!pal_ret_fault(&p,PAL_R_PAGE,VM) && p.state==PAL_R_REFUSED && p.reason==PAL_R_REASON_PUBLISH);
    assert(!p.steps && p.value==0x5a && maps==1 && !access && rawget(0x24)==0x100UL);
    bad_nul=1;
    assert(pal_ret_control(&p,PAL_VM_NOT_EXECUTABLE,VM,0)==PAL_Q_OK && p.mapped);
    assert(pal_ret_control(&p,PAL_VM_DESTROY,VM,0)==PAL_Q_OK && !free_count);
    puts("PASS: reservation/code/client/closure refusals, RF completion, TF refusal, wrong event/VM, terminal publication fault and no free after failed revocation");
}
static void reservation_observations(void)
{
    unsigned test,expected;
    /* Early refusal is never converted into a late assignment, even
     * when Windows subsequently claims the page (v0270 evidence). */
    for(test=0;test<5u;++test) {
        reset(); current=0;
        switch(test) {
        case 0: conflict=1; expected=PAL_R_PF_GLOBAL_CLAIM; break;
        case 1: fail_global=1; expected=PAL_R_PF_GLOBAL_QUERY; break;
        case 2: silent_global=1; expected=PAL_R_PF_GLOBAL_CLAIM; break;
        case 3: fail_assigned=1; expected=PAL_R_PF_ASSIGN_REFUSED; break;
        default: expected=PAL_R_PF_EARLY_MISSING; break;
        }
        if(test!=4u) assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_OK);
        assert(!assigned && !hook && !p.reserved && !pte_queries && !current_queries);
        vm_services=1; current=SYS; late_conflict=1;
        fail_global=silent_global=0;
        init_pte=0x0012b267UL;
        assert(pal_ret_control(&p,PAL_VM_DEVICE_INIT,SYS,SYS)==PAL_Q_INSTALL);
        assert(!assigned && !hook && !p.reserved && p.reason==PAL_R_REASON_RESERVATION);
        assert(issue(PAL_R_DIAG)==expected && q.edx==p.observed &&
               ((q.edi<<16)|q.esi)==init_pte);
        assert(issue(PAL_R_CLAIMS)==0 && q.edx==1 && q.esi==0 && q.edi==1);
        assert(issue(PAL_R_EARLY)==(p.early_claim&0xffffUL) &&
               ((q.edx<<16)|q.ecx)==p.early_claim &&
               ((q.edi<<16)|q.esi)==p.early_readback);
        assert(!stores && !maps && !allocs && !reads);
    }
    reset(); fail_assigned=assign_partial=1;
    assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_FAIL && assigned && !hook);
    reset(); silent_readback=1;
    assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_FAIL && assigned && !hook);
    /* Every late proof is compulsory after successful acquisition.
     * A duplicate critical event or invalid system handle also vetoes. */
    for(test=0;test<9u;++test) {
        reset(); current=0;
        assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_OK && p.reserved);
        assert(!pte_queries && !current_queries && queries==2);
        if(test==8u) {
            assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_FAIL);
            assert(!hook && queries==2); continue;
        }
        vm_services=1; current=SYS;
        switch(test) {
        case 0: current=VM; expected=PAL_R_PF_CONTEXT; break;
        case 1: fail_global=1; expected=PAL_R_PF_GLOBAL_QUERY; break;
        case 2: late_global_lost=1; expected=PAL_R_PF_LATE_GLOBAL_LOST; break;
        case 3: fail_system=1; expected=PAL_R_PF_SYSTEM_QUERY; break;
        case 4: late_system_lost=1; expected=PAL_R_PF_LATE_SYSTEM_LOST; break;
        case 5: fail_pte=1; expected=PAL_R_PF_PTE_QUERY; break;
        case 6: silent_pte=1; expected=PAL_R_PF_PTE_QUERY; break;
        default: silent_global=1; expected=PAL_R_PF_LATE_GLOBAL_LOST; break;
        }
        assert(pal_ret_control(&p,PAL_VM_DEVICE_INIT,SYS,SYS)==PAL_Q_FAIL);
        assert(p.preflight==expected && !hook && !maps && !reads && !allocs);
    }
    reset(); current=0;
    assert(pal_ret_control(&p,PAL_VM_SYS_CRITICAL_INIT,0,0)==PAL_Q_OK && p.reserved);
    vm_services=1; current=SYS; init_pte=0x0012b267UL;
    assert(pal_ret_control(&p,PAL_VM_DEVICE_INIT,SYS,VM)==PAL_Q_FAIL && !hook);
    assert(pal_ret_control(&p,PAL_VM_DEVICE_INIT,SYS,SYS)==PAL_Q_INSTALL && hook);
    /* PTE is observed after legitimate early claim, never accessed. */
    assert(p.prior_pte==init_pte && !maps && !stores && !reads);
    assert(issue(PAL_R_EARLY)==0 && q.edx==0 && q.esi==0 && q.edi==1);
    assert(pal_ret_control(&p,PAL_VM_CREATE,VM,0)==PAL_Q_OK);
    guest_lost=1;
    assert(pal_ret_control(&p,PAL_VM_INIT,VM,0)==PAL_Q_OK && !p.live &&
           p.state==PAL_R_REFUSED && p.preflight==PAL_R_PF_GUEST_CLAIM);
    current=VM;
    assert(issue(PAL_R_ARM)==PAL_R_REFUSED && !maps);
    assert(pal_ret_control(&p,PAL_VM_NOT_EXECUTABLE,VM,0)==PAL_Q_OK);
    assert(pal_ret_control(&p,PAL_VM_DESTROY,VM,0)==PAL_Q_OK && free_count==1);
    for(test=0;test<3u;++test) {
        setup();
        assert(p.observed&PAL_R_OB_GUEST);
        if(test==0) guest_lost=1;
        else if(test==1) fail_guest=1;
        else silent_guest=1;
        assert(issue(PAL_R_ARM)==PAL_R_REFUSED && !maps && !closes &&
               p.preflight==PAL_R_PF_GUEST_CLAIM && !(p.observed&PAL_R_OB_GUEST));
    }
    puts("PASS: early global reservation, late VM proofs, v0270 claim conflict evidence, no system mapping, fresh guest claim, partial assignment veto");
}

int main(void)
{
    retire_success(); refusals(); reservation_observations(); return 0;
}
