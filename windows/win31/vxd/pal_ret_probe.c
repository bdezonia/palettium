/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_ret_probe.h"
#include <stddef.h>

#ifdef __WATCOMC__
typedef char state_size[sizeof(PAL_RetProbe)==252?1:-1];
typedef char frame_size[(sizeof(PAL_QueryFrame)==32 &&
    offsetof(PAL_QueryFrame,eax)==28 && offsetof(PAL_QueryFrame,edi)==0)?1:-1];
#endif
#define PTE_FRAME 0xfffff000UL
#define PTE_ACCESS 7UL
#define PTE_RW 3UL
#define PTE_USER_PRESENT 5UL
#define PAGE_WORD 6u
#define PAGE_MASK 0x10000UL
/* Native operations remain the same ones exercised by v0272.
 * Probe-specific D0 admission and exact test sequence stay local. */
static const PAL_Win31V86Io native_io={
    pal_ret_native_current,pal_ret_native_client,pal_ret_native_pte,
    pal_ret_native_read,pal_ret_native_write32
};
static const rg_u8 sequence[PAL_R_CODE_LEN]={
    0x26,0xc6,0x06,0x21,0x00,0x5a,0x42,
    0x26,0x8a,0x26,0x21,0x00,0x42
};
static int observe_pte(unsigned long a,unsigned long *v)
{
    return pal_win31_v86_pte(&native_io,a,v);
}
static int pte(unsigned long a,unsigned long mask,unsigned long *v)
{
    return observe_pte(a,v) && (*v&mask)==mask;
}
static int client(PAL_RetProbe *p,unsigned long vm,unsigned long query_frame)
{
    return vm==p->guest && pal_win31_v86_bind(&native_io,&p->client,vm,query_frame);
}
static int snapshot(PAL_RetProbe *p,RG_V86Frame *f)
{
    return pal_win31_v86_snapshot(&native_io,&p->client,p->guest,f);
}
static int aliases(PAL_RetProbe *p,unsigned long a,unsigned long mask,
                   unsigned long *frame)
{
    return pal_win31_v86_alias(&native_io,&p->client,a,mask,frame);
}
static int fetch(void *cookie,rg_offset a,rg_u8 *v)
{
    PAL_RetProbe *p=cookie;
    unsigned long f;
    if(a<p->code || a-p->code>=PAL_R_CODE_LEN ||
       !aliases(p,a,PTE_USER_PRESENT,&f) || f!=p->code_pfn ||
       f==p->pfn) return 0;
    *v=pal_ret_native_read(p->client.high+a); return 1;
}
static int code_ok(PAL_RetProbe *p)
{
    unsigned i;
    rg_u8 v;
    for(i=0;i<PAL_R_CODE_LEN;++i)
        if(!fetch(p,p->code+i,&v) || v!=sequence[i]) return 0;
    return 1;
}
static int map_back(PAL_RetProbe *p)
{
    unsigned long f;
    /* Before calling, regard even a failed attempt as a possibly
     * live mapping; never release a possibly referenced block. */
    unsigned long entry;
    /* Fixed PG_SYS allocation must still resolve to our own PFN. */
    if(!p->block || !p->backing || !pte(p->backing,PTE_RW,&entry) ||
       (entry&PTE_FRAME)!=p->pfn) return 0;
    p->mapped=1;
    return pal_ret_native_map(p->block,p->guest) &&
           aliases(p,PAL_R_LINEAR,PTE_ACCESS,&f) && f==p->pfn;
}
static int closed(PAL_RetProbe *p)
{
    return pal_win31_v86_closed(&native_io,&p->client,PAL_R_PAGE);
}
static void refused(PAL_RetProbe *p,unsigned long reason)
{
    p->state=PAL_R_REFUSED;
    if(!p->reason) p->reason=reason;
}
static int fallback(PAL_RetProbe *p,unsigned long reason)
{
    refused(p,reason);
    /* Retry only the original unconsumed instruction on the private
     * fallback page, never on a physical D0000 mapping or NUL page. */
    return map_back(p);
}
/* A global claim made during critical init must also be visible
 * in the exact guest before any V86 mapping or closure. */
static int guest_claim(PAL_RetProbe *p,unsigned long vm)
{
    unsigned long bits[9];
    unsigned i;
    if(!p->reserved || !vm || vm!=p->guest || vm==p->system) return 0;
    for(i=0;i<9u;++i) bits[i]=0;
    if(!pal_ret_native_query(vm,bits) || !(bits[PAGE_WORD]&PAGE_MASK)) {
        p->observed &= ~PAL_R_OB_GUEST;
        p->preflight=PAL_R_PF_GUEST_CLAIM;
        return 0;
    }
    p->observed|=PAL_R_OB_GUEST;
    return 1;
}
/* Diagnostic only. Raw VMCB status and time are observations, never
 * evidence that arbitrary guest instructions may be retired. */
static int sample(PAL_RetProbe *p,unsigned long vm,unsigned n)
{
    unsigned long *s=p->context[n];
    s[0]=pal_ret_native_status(vm);
    s[1]=pal_guest_system_ms();
    s[2]=pal_ret_native_reentry();
    s[3]=0x10000UL|pal_ret_native_debug();
    return s[0]!=0xffffffffUL && !s[2] && s[3]==0x10000UL;
}
static int arm(PAL_RetProbe *p,unsigned long vm,unsigned long cf,unsigned ip,unsigned cs)
{
    RG_V86Frame f;
    unsigned long code=(unsigned long)cs*16UL+ip;
    if(p->state==PAL_R_WAIT && p->live && !p->closing && !p->busy &&
       vm==p->guest && p->cycles<2 && cf && cs==p->code_cs && ip==p->code_ip &&
       client(p,vm,cf) && snapshot(p,&f) && f.seg[RG_V86_CS]==cs &&
       (f.flags&0x30100UL)==0x20000UL && code_ok(p) && closed(p) &&
       !pal_ret_native_reentry() && !pal_ret_native_debug()) {
        p->state=PAL_R_RETRY;
        return 1;
    }
    if(p->state!=PAL_R_READY || !p->live || p->closing ||
       vm!=p->guest || !p->block) return 0;
    p->arm_stage=PAL_R_AS_CLIENT;
    if(!cf) { p->client.detail=PAL_R_CL_CALLBACK; refused(p,PAL_R_REASON_CLIENT); return 0; }
    if(!client(p,vm,cf) || !snapshot(p,&f)) {
        refused(p,PAL_R_REASON_CLIENT); return 0;
    }
    if(!sample(p,vm,0)) { refused(p,PAL_R_REASON_CONTEXT); return 0; }
    if(f.seg[RG_V86_CS]!=cs) {
        p->client.detail=PAL_R_CL_CS; refused(p,PAL_R_REASON_CLIENT); return 0;
    }
    if(!(f.flags&0x20000UL) || (f.flags&0x10100UL)) {
        p->client.detail=PAL_R_CL_FLAGS; refused(p,PAL_R_REASON_CLIENT); return 0;
    }
    p->arm_stage=PAL_R_AS_CODE_RANGE;
    p->code=code; p->code_cs=cs; p->code_ip=ip;
    if(code<0x10000UL || code>0xa0000UL-PAL_R_CODE_LEN ||
       ip>0xffffu-PAL_R_CODE_LEN || (code&4095UL)>4096u-PAL_R_CODE_LEN) {
        refused(p,PAL_R_REASON_CODE); return 0;
    }
    p->arm_stage=PAL_R_AS_CODE_ALIAS;
    if(!aliases(p,code,PTE_USER_PRESENT,&p->code_pfn)) {
        refused(p,PAL_R_REASON_CODE); return 0;
    }
    p->arm_stage=PAL_R_AS_CODE_PFN;
    if(p->code_pfn==p->pfn || !p->code_pfn ||
       (p->code_pfn>=0xa0000UL && p->code_pfn<0x100000UL)) {
        refused(p,PAL_R_REASON_CODE); return 0;
    }
    p->arm_stage=PAL_R_AS_CODE_BYTES;
    if(!code_ok(p)) { refused(p,PAL_R_REASON_CODE); return 0; }
    p->arm_stage=PAL_R_AS_GUEST;
    if(!guest_claim(p,vm)) { refused(p,PAL_R_REASON_RESERVATION); return 0; }
    p->arm_stage=PAL_R_AS_MAPPING;
    if(!map_back(p)) { refused(p,PAL_R_REASON_MAP); return 0; }
    p->arm_stage=PAL_R_AS_CLOSURE;
    if(!pal_ret_native_close(vm) || !closed(p)) {
        /* Arm is refused; DOS never touches test page. Retain the
         * block even if we cannot restore mapping at this point. */
        fallback(p,PAL_R_REASON_CLOSE); return 0;
    }
    p->arm_stage=PAL_R_AS_ARMED;
    p->value=0x39; p->state=PAL_R_ARMED; return 1;
}

/* Probe event updates only its private emulated byte; fallback
 * backing is deliberately unchanged. No D0 access or mapping. */
static int probe_event(void *cookie,const RG_V86Byte *b,rg_u8 *value)
{
    PAL_RetProbe *p=cookie;
    if(b->writing) p->value=b->value;
    else *value=(rg_u8)p->value;
    return 1;
}
/* Return 1 only for a safe retry on the owned page OR real retirement.
 * Both aliases remain closed across successful emulated accesses. */
int PAL_LIFE_CALL pal_ret_fault(PAL_RetProbe *p,unsigned long page,unsigned long vm)
{
    RG_V86Frame f,decoded_frame;
    RG_V86Byte b;
    PAL_Win31V86Completion rc;
    unsigned long flags,ip;
    unsigned i;
    if(!p || !p->hooked || page!=PAL_R_PAGE || vm!=p->guest ||
       !p->live || p->closing || p->busy || pal_ret_native_current()!=vm ||
       !p->block || !p->client.high) return 0;
    p->busy=1; ++p->faults;
    /* The same known write now retries on allocated RAM. Never advance
     * IP or publish any client register for a native mapping retry. */
    if(p->state==PAL_R_RETRY && p->steps==2 && p->cycles<2 &&
       p->faults==3+p->cycles && closed(p) && snapshot(p,&f) &&
       (f.flags&0x20100UL)==0x20000UL &&
       f.seg[RG_V86_CS]==p->code_cs && f.ip==p->code_ip &&
       f.seg[RG_V86_ES]==PAL_R_SEG && (f.gpr[RG_V86_AX]&0xffffUL)==0x127bUL &&
       (f.gpr[RG_V86_DX]&0xffffUL)==0x1234UL && code_ok(p) &&
       !pal_ret_native_debug() && !pal_ret_native_reentry() && map_back(p)) {
        p->state=PAL_R_OPEN; p->busy=0; return 1;
    }
    if(p->state!=PAL_R_ARMED || p->steps>=2 || !closed(p) ||
       !snapshot(p,&f)) {
        refused(p,PAL_R_REASON_EVENT); p->busy=0; return 0;
    }
    if(!sample(p,vm,(unsigned)p->steps+1u)) {
        refused(p,PAL_R_REASON_CONTEXT); p->busy=0; return 0;
    }
    flags=f.flags;
    if(p->faults==1) p->first_flags=flags;
    p->last_flags=flags;
    ip=p->code_ip+(p->steps?7UL:0UL);
    if(f.seg[RG_V86_CS]!=p->code_cs || f.ip!=ip ||
       f.seg[RG_V86_ES]!=PAL_R_SEG ||
       (f.gpr[RG_V86_AX]&0xffffUL)!=0x127bUL ||
       (f.gpr[RG_V86_DX]&0xffffUL)!=(0x1234UL+p->steps) ||
       !code_ok(p)) {
        refused(p,PAL_R_REASON_EVENT); p->busy=0; return 0;
    }
    /* 80386 PRM 12.3.1.1: fault entry saves RF=1; ordinary MOV
     * clears RF upon successful completion. This isolated known
     * sequence has no debug breakpoints or interrupt-shadow event.
     * Record original RF, normalize ONLY the restart bit for the
     * strict shared decoder, and clear it in saved flags on commit.
     * This is not a change to the generic/production decoder. */
    decoded_frame=f;
    decoded_frame.flags &= ~0x10000UL;
    if(rg_v86_byte_decode(&decoded_frame,fetch,p,&b)!=RG_V86_DECODE_OK ||
       b.address!=PAL_R_LINEAR+PAL_R_OFFSET ||
       (p->steps?(b.writing || b.reg!=4u || b.length!=5u):
                 (!b.writing || b.value!=0x5a || b.length!=6u))) {
        i=(unsigned)fallback(p,PAL_R_REASON_DECODE); p->busy=0; return (int)i;
    }
    rc=pal_win31_v86_complete(&native_io,&p->client,page,&f,&b,1u,probe_event,p);
    if(rc!=PAL_V86_COMPLETE_RETIRED) {
        refused(p,rc==PAL_V86_COMPLETE_PUBLISH_FAILED?PAL_R_REASON_PUBLISH:PAL_R_REASON_EVENT);
        p->busy=0; return 0;
    }
    ++p->steps; p->busy=0; return 1;
}

static void prepare(PAL_RetProbe *p,unsigned long vm)
{
    rg_u8 *linear=NULL,*checked=NULL;
    p->guest=vm;
    p->block=pal_mem_native_allocate(NULL,1,&linear);
    p->alloc_linear=(unsigned long)linear;
    p->alloc_detail=PAL_R_AL_NO_HANDLE;
    if(!p->block) goto failed;
    p->alloc_detail=PAL_R_AL_NUL_HANDLE;
    if(p->block==pal_ret_native_nul()) { p->block=0; goto failed; }
    p->alloc_detail=PAL_R_AL_NO_ADDRESS;
    if(!linear) goto failed;
    p->alloc_detail=PAL_R_AL_COUNT;
    p->alloc_count=pal_mem_native_info(NULL,p->block,&checked);
    p->alloc_checked=(unsigned long)checked;
    if(p->alloc_count!=1) goto failed;
    p->alloc_detail=PAL_R_AL_ADDRESS_MISMATCH;
    if(checked!=linear) goto failed;
    p->alloc_detail=PAL_R_AL_LINEAR;
    if(p->alloc_linear<0x400000UL || (p->alloc_linear&4095UL)) goto failed;
    p->alloc_detail=PAL_R_AL_PTE_QUERY;
    if(!observe_pte(p->alloc_linear,&p->alloc_pte)) goto failed;
    p->alloc_detail=PAL_R_AL_PTE_ACCESS;
    if((p->alloc_pte&PTE_RW)!=PTE_RW) goto failed;
    p->alloc_detail=PAL_R_AL_PFN;
    if((p->alloc_pte&PTE_FRAME)<0x100000UL) goto failed;
    p->backing=p->alloc_linear; p->pfn=p->alloc_pte&PTE_FRAME;
    /* The fixed PG_SYS page belongs to our allocation, independent
     * of the U/S bit. No physical D0000 access or V86 map here. */
    pal_ret_native_write(p->backing+PAL_R_OFFSET,0x39);
    p->alloc_detail=PAL_R_AL_OK;
    p->state=PAL_R_PREPARED;
    return;
failed:
    refused(p,PAL_R_REASON_ALLOC);
}

/* The global device bitmap is available independently of a VM.
 * Acquire the fixed, operator-verified unused page before VMM memory
 * management can claim it. No current VM, PTE or mapping calls here. */
static int reserve_early(PAL_RetProbe *p)
{
    unsigned long bits[9];
    unsigned i;
    int assigned;
    for(i=0;i<9u;++i) bits[i]=0xffffffffUL;
    if(!pal_ret_native_query(0,bits)) {
        p->preflight=PAL_R_PF_GLOBAL_QUERY; return PAL_Q_OK;
    }
    p->early_claim=bits[PAGE_WORD];
    p->observed|=PAL_R_OB_EARLY_QUERY;
    if(p->early_claim&PAGE_MASK) {
        p->preflight=PAL_R_PF_GLOBAL_CLAIM; return PAL_Q_OK;
    }
    assigned=pal_ret_native_assign();
    if(assigned) p->observed|=PAL_R_OB_ASSIGNED;
    /* A failed assignment must prove the bit stayed clear. A
     * successful assignment must prove it is now set. */
    for(i=0;i<9u;++i) bits[i]=assigned?0UL:0xffffffffUL;
    if(!pal_ret_native_query(0,bits)) return PAL_Q_FAIL;
    p->early_readback=bits[PAGE_WORD];
    p->observed|=PAL_R_OB_EARLY_POSTQUERY;
    if(!assigned) {
        if(p->early_readback&PAGE_MASK) return PAL_Q_FAIL;
        p->preflight=PAL_R_PF_ASSIGN_REFUSED; return PAL_Q_OK;
    }
    if(!(p->early_readback&PAGE_MASK)) return PAL_Q_FAIL;
    p->observed|=PAL_R_OB_READBACK;
    p->reserved=1;
    return PAL_Q_OK;
}

/* The actual system VM and its page tables are meaningful at
 * Device_Init. The bitmap MUST still reflect our proven early
 * acquisition. The system PTE is diagnostic only: it is neither
 * an ownership grant nor a source/destination for any access. */
static unsigned long late_observations(PAL_RetProbe *p,unsigned long vm)
{
    unsigned long bits[9];
    unsigned i;
    if(pal_ret_native_current()!=vm) return PAL_R_PF_CONTEXT;
    p->observed|=PAL_R_OB_CURRENT;
    for(i=0;i<9u;++i) bits[i]=0;
    if(pal_ret_native_query(0,bits)) {
        p->global_claim=bits[PAGE_WORD]; p->observed|=PAL_R_OB_GLOBAL;
    }
    for(i=0;i<9u;++i) bits[i]=0;
    if(pal_ret_native_query(vm,bits)) {
        p->system_claim=bits[PAGE_WORD]; p->observed|=PAL_R_OB_SYSTEM;
    }
    p->prior_pte=0xffffffffUL;
    if(pal_ret_native_pte(PAL_R_LINEAR,&p->prior_pte) &&
       p->prior_pte!=0xffffffffUL) p->observed|=PAL_R_OB_PTE;
    if(!(p->observed&PAL_R_OB_GLOBAL)) return PAL_R_PF_GLOBAL_QUERY;
    if(!(p->global_claim&PAGE_MASK)) return PAL_R_PF_LATE_GLOBAL_LOST;
    if(!(p->observed&PAL_R_OB_SYSTEM)) return PAL_R_PF_SYSTEM_QUERY;
    if(!(p->system_claim&PAGE_MASK)) return PAL_R_PF_LATE_SYSTEM_LOST;
    if(!(p->observed&PAL_R_OB_PTE)) return PAL_R_PF_PTE_QUERY;
    return PAL_R_PF_OK;
}

int PAL_LIFE_CALL pal_ret_control(PAL_RetProbe *p,unsigned long msg,
                                 unsigned long vm,unsigned long checked)
{
    unsigned long entry,nul,low_entry,detail;
    if(!p) return PAL_Q_FAIL;
    if(msg==PAL_VM_SYS_CRITICAL_INIT) {
        if(p->observed&(PAL_R_OB_CRITICAL|PAL_R_OB_DEVICE)) return PAL_Q_FAIL;
        p->observed|=PAL_R_OB_CRITICAL;
        p->state=PAL_R_UNAVAILABLE;
        return reserve_early(p);
    }
    if(msg==PAL_VM_DEVICE_INIT) {
        if((p->observed&PAL_R_OB_DEVICE) || !vm || vm!=checked) return PAL_Q_FAIL;
        p->observed|=PAL_R_OB_DEVICE|PAL_R_OB_HANDLE;
        p->state=PAL_R_UNAVAILABLE; p->system=vm;
        detail=late_observations(p,vm);
        if(!p->reserved) {
            /* Preserve the reason for the early refusal. Later
             * claimed bits never constitute proof of our ownership. */
            if(!p->preflight) p->preflight=PAL_R_PF_EARLY_MISSING;
            p->reason=PAL_R_REASON_RESERVATION; return PAL_Q_INSTALL;
        }
        p->preflight=detail;
        if(detail!=PAL_R_PF_OK) return PAL_Q_FAIL;
        if(!pal_ret_native_hook()) return PAL_Q_FAIL;
        p->hooked=1; p->observed|=PAL_R_OB_HOOKED;
        return PAL_Q_INSTALL;
    }
    if(msg==PAL_VM_SYS_VM_TERMINATE || msg==PAL_VM_SYSTEM_EXIT ||
       msg==PAL_VM_SYS_CRITICAL_EXIT) { p->closing=1; return PAL_Q_OK; }
    if(!p->hooked || p->closing || !vm || vm==p->system) return PAL_Q_OK;
    if(msg==PAL_VM_CREATE && !p->guest) prepare(p,vm);
    if(vm!=p->guest) return PAL_Q_OK;
    if(msg==PAL_VM_INIT && p->state==PAL_R_PREPARED) {
        if(guest_claim(p,vm)) { p->live=1; p->state=PAL_R_READY; }
        else refused(p,PAL_R_REASON_RESERVATION);
    }
    if(msg==PAL_VM_NOT_EXECUTABLE) {
        p->live=0;
        if(p->mapped) {
            /* No guest execution after this notification. Remove
             * our reference before freeing; if uncertain retain it
             * through session exit. Never map NUL while runnable. */
            nul=pal_ret_native_nul();
            if(!nul || nul==p->block || !pal_ret_native_map(nul,vm) ||
               !observe_pte(p->client.high+PAL_R_LINEAR,&entry) ||
               !(entry&1UL) || (entry&PTE_FRAME)==p->pfn ||
               (pal_ret_native_current()==vm &&
                (!observe_pte(PAL_R_LINEAR,&low_entry) ||
                 !(low_entry&1UL) || (low_entry&PTE_FRAME)!=(entry&PTE_FRAME)))) {
                refused(p,PAL_R_REASON_TEARDOWN); return PAL_Q_OK;
            }
            p->detach=1;
            if(!pal_ret_native_close(vm) ||
               !observe_pte(p->client.high+PAL_R_LINEAR,&entry) || (entry&PTE_ACCESS) ||
               (pal_ret_native_current()==vm &&
                (!observe_pte(PAL_R_LINEAR,&low_entry) || (low_entry&PTE_ACCESS)))) {
                refused(p,PAL_R_REASON_TEARDOWN); return PAL_Q_OK;
            }
            p->detach=2; p->mapped=0;
        }
    }
    if(msg==PAL_VM_DESTROY && !p->live && !p->mapped && p->block) {
        if(pal_mem_native_free(NULL,p->block)) {
            p->block=0;
            if(p->detach==2) p->detach=3;
        }
        else refused(p,PAL_R_REASON_TEARDOWN);
        /* Never reuse guest or rearm this one-shot session. */
    }
    return PAL_Q_OK;
}
/* Each pass starts with a verified closure. Check the entire private
 * backing after the client writes, while both aliases are closed. */
static int direct(PAL_RetProbe *p,unsigned long vm,unsigned long cf,unsigned cmd)
{
    unsigned long entry,frame;
    unsigned i;
    if(!vm || vm!=p->guest || p->busy || !p->live || p->closing || !cf ||
       !p->mapped || !p->block || p->cycles>=2 ||
       !client(p,vm,cf) || pal_ret_native_reentry() || pal_ret_native_debug() ||
       !pte(p->backing,PTE_RW,&entry) || (entry&PTE_FRAME)!=p->pfn ||
       !aliases(p,PAL_R_LINEAR,PTE_ACCESS,&frame) || frame!=p->pfn) return 0;
    if(cmd==PAL_R_DIRECT) {
        if(p->state!=PAL_R_PASS || p->faults!=2 || p->cycles) return 0;
    } else if(p->state!=PAL_R_OPEN || p->faults!=3+p->cycles) return 0;
    if(!pal_ret_native_close(vm) || !closed(p)) {
        refused(p,PAL_R_REASON_CLOSE); return 0;
    }
    if(cmd==PAL_R_CHECK) {
        for(i=0;i<4096u;++i)
            if(pal_ret_native_read(p->backing+i)!=PAL_R_PATTERN(i,p->cycles+1)) {
                p->offset_error=i+1u;
                refused(p,PAL_R_REASON_EVENT); return 0;
            }
        ++p->cycles;
    }
    p->state=p->cycles==2?PAL_R_DONE:PAL_R_WAIT;
    return 1;
}
static unsigned low(unsigned long v) { return (unsigned)(v&0xffffUL); }
static void put(unsigned long *r,unsigned v) { *r=(*r&~0xffffUL)|(v&0xffffu); }

int PAL_LIFE_CALL pal_ret_reply(PAL_RetProbe *p,unsigned long vm,PAL_QueryFrame *q)
{
    unsigned cmd,armed=0;
    unsigned long backing_pte;
    /* Only the narrow diagnostic multiplex signature is consumed. */
    if(!p || !q || low(q->eax)!=PAL_R_AX || low(q->ebx)!=PAL_R_BX ||
       low(q->ecx)!=PAL_R_CX) return 0;
    cmd=low(q->edx);
    if(cmd==PAL_R_ARM) {
        armed=(unsigned)arm(p,vm,pal_ret_native_frame_address(q),low(q->esi),low(q->edi));
    } else {
        if(cmd==PAL_R_DIRECT || cmd==PAL_R_CHECK || cmd==PAL_R_END) {
            unsigned good;
            if(low(q->esi)!=PAL_R_VERSION || low(q->edi)!=PAL_R_DI ||
               !vm || vm==p->system || vm!=pal_ret_native_current() || p->closing) return 0;
            if(cmd==PAL_R_END)
                good=p->state==PAL_R_DONE && p->cycles==2 && p->faults==4 &&
                     p->detach==3 && !p->live && !p->block && !p->mapped;
            else {
                if(vm!=p->guest || !p->live) return 0;
                good=direct(p,vm,pal_ret_native_frame_address(q),cmd);
            }
            put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
            put(&q->ecx,good?low(p->state):PAL_R_REFUSED);
            put(&q->edx,low(p->cycles)); put(&q->esi,low(p->faults));
            put(&q->edi,cmd==PAL_R_END?low(p->detach):low(p->offset_error));
            return 1;
        }
        if(cmd>=PAL_R_CONTEXT && cmd<PAL_R_CONTEXT+8u) {
            const unsigned long *s;
            if(low(q->esi)!=PAL_R_VERSION || low(q->edi)!=PAL_R_DI ||
               !vm || vm!=p->guest || !p->live) return 0;
            s=&p->context[(cmd-PAL_R_CONTEXT)/2u][(cmd&1u)*2u];
            put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
            put(&q->ecx,low(s[0])); put(&q->edx,low(s[0]>>16));
            put(&q->esi,low(s[1])); put(&q->edi,low(s[1]>>16));
            return 1;
        }
        if((cmd!=PAL_R_QUERY && cmd!=PAL_R_FINISH && cmd!=PAL_R_FLAGS &&
            cmd!=PAL_R_DIAG && cmd!=PAL_R_CLAIMS && cmd!=PAL_R_EARLY &&
            cmd!=PAL_R_AINFO && cmd!=PAL_R_AADDR && cmd!=PAL_R_CINFO &&
            cmd!=PAL_R_CADDR && cmd!=PAL_R_CPTE && cmd!=PAL_R_CCODE) ||
           low(q->esi)!=PAL_R_VERSION || low(q->edi)!=PAL_R_DI) return 0;
        if(cmd==PAL_R_DIAG || cmd==PAL_R_CLAIMS || cmd==PAL_R_EARLY) {
            /* Read-only boot observations, also available when the
             * probe deliberately did not hook or allocate a page. */
            put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
            if(cmd==PAL_R_DIAG) {
                put(&q->ecx,low(p->preflight));
                put(&q->edx,low(p->observed));
                put(&q->esi,low(p->prior_pte));
                put(&q->edi,low(p->prior_pte>>16));
            } else if(cmd==PAL_R_EARLY) {
                put(&q->ecx,low(p->early_claim));
                put(&q->edx,low(p->early_claim>>16));
                put(&q->esi,low(p->early_readback));
                put(&q->edi,low(p->early_readback>>16));
            } else {
                put(&q->ecx,low(p->global_claim));
                put(&q->edx,low(p->global_claim>>16));
                put(&q->esi,low(p->system_claim));
                put(&q->edi,low(p->system_claim>>16));
            }
            return 1;
        }
        if(cmd==PAL_R_AINFO || cmd==PAL_R_AADDR ||
           cmd==PAL_R_CINFO || cmd==PAL_R_CADDR ||
           cmd==PAL_R_CPTE || cmd==PAL_R_CCODE) {
            unsigned long a=0,b=0;
            if(vm && vm==p->guest) {
                switch(cmd) {
                case PAL_R_AINFO:
                    a=(p->alloc_count<<16)|p->alloc_detail; b=p->alloc_pte; break;
                case PAL_R_AADDR:
                    a=p->alloc_linear; b=p->alloc_checked; break;
                case PAL_R_CINFO:
                    a=(p->arm_stage<<16)|p->client.detail; b=p->client.callback_frame; break;
                case PAL_R_CADDR:
                    a=p->client.candidate; b=p->client.high_candidate; break;
                case PAL_R_CPTE:
                    a=p->client.first_pte; b=p->client.last_pte; break;
                case PAL_R_CCODE:
                    a=p->code; b=p->code_pfn; break;
                }
            }
            put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
            put(&q->ecx,low(a)); put(&q->edx,low(a>>16));
            put(&q->esi,low(b)); put(&q->edi,low(b>>16));
            return 1;
        }
        if(cmd==PAL_R_FLAGS) {
            put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
            put(&q->ecx,vm==p->guest?low(p->first_flags):0);
            put(&q->edx,vm==p->guest?low(p->first_flags>>16):0);
            put(&q->esi,vm==p->guest?low(p->last_flags):0);
            put(&q->edi,vm==p->guest?low(p->last_flags>>16):0);
            return 1;
        }
        if(cmd==PAL_R_FINISH && vm==p->guest && p->live && p->state==PAL_R_ARMED) {
            if(!sample(p,vm,3)) refused(p,PAL_R_REASON_CONTEXT);
            else if(p->steps==2 && p->faults==2 && p->value==0x5a &&
               client(p,vm,pal_ret_native_frame_address(q)) && closed(p) &&
               pte(p->backing,PTE_RW,&backing_pte) &&
               (backing_pte&PTE_FRAME)==p->pfn && pal_ret_native_read(p->backing+PAL_R_OFFSET)==0x39 && map_back(p))
                p->state=PAL_R_PASS;
            else fallback(p,PAL_R_REASON_FINISH);
        }
    }
    put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
    put(&q->ecx,cmd==PAL_R_ARM?(armed?PAL_R_ARMED:PAL_R_REFUSED):
         (vm==p->guest && p->live?low(p->state):PAL_R_UNAVAILABLE));
    put(&q->edx,(unsigned)(p->reason|(p->steps<<8)));
    put(&q->esi,low(p->first_flags>>16));
    put(&q->edi,low(p->last_flags>>16)|(unsigned)((p->faults&255UL)<<8));
    return 1;
}
