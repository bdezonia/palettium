/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_ret_probe.h"
#include <stddef.h>

#ifdef __WATCOMC__
typedef char state_size[sizeof(PAL_RetProbe)==172?1:-1];
typedef char frame_size[(sizeof(PAL_QueryFrame)==32 &&
    offsetof(PAL_QueryFrame,eax)==28 && offsetof(PAL_QueryFrame,edi)==0)?1:-1];
#endif
#define PTE_FRAME 0xfffff000UL
#define PTE_ACCESS 7UL
#define PTE_RW 3UL
#define PTE_USER_PRESENT 5UL
#define PAGE_WORD 6u
#define PAGE_MASK 0x10000UL
#define CLIENT_BYTES 0x48UL

/* Candidate Win3.1 frame offsets from v0268 period evidence.
 * VMCB client pointer is authoritative only after native qualification.
 * Do not interpret error, reserved, alternate-frame or padding fields. */
static const unsigned gpr_off[8]={0x1c,0x18,0x14,0x10,0x30,0x08,0x04,0x00};
static const unsigned seg_off[6]={0x38,0x28,0x34,0x3c,0x40,0x44};
static const rg_u8 sequence[PAL_R_CODE_LEN]={
    0x26,0xc6,0x06,0x21,0x00,0x5a,0x42,
    0x26,0x8a,0x26,0x21,0x00,0x42
};
static unsigned long get32(unsigned long a)
{
    unsigned i;
    unsigned long v=0;
    for(i=0;i<4u;++i) v|=(unsigned long)pal_ret_native_read(a+i)<<(8u*i);
    return v;
}
/* A successful service return with an unwritten output is not
 * a page proof, even for a negative (nonpresent) predicate. */
static int observe_pte(unsigned long a,unsigned long *v)
{
    *v=0xffffffffUL;
    return pal_ret_native_pte(a,v) && *v!=0xffffffffUL;
}
static int pte(unsigned long a,unsigned long mask,unsigned long *v)
{
    return observe_pte(a,v) && (*v&mask)==mask;
}
/* Win3.1 KB Q78325: general user/supervisor page protection was
 * not implemented. U/S is NOT evidence of ownership of PG_SYS
 * or a VMM client frame. The exact native pointers, current VM,
 * allocation handle and verified present/writable pages are the
 * authority here. V86 aliases still require actual access bits. */
static int client(PAL_RetProbe *p,unsigned long vm,unsigned long query_frame)
{
    unsigned long h=0,c;
    p->client_detail=PAL_R_CL_CONTEXT;
    if(!vm || vm!=p->guest || pal_ret_native_current()!=vm) return 0;
    c=pal_ret_native_client(vm,&h);
    p->client_candidate=c; p->high_candidate=h;
    if(query_frame) p->callback_frame=query_frame;
    p->frame_first_pte=p->frame_last_pte=0xffffffffUL;
    p->client_detail=PAL_R_CL_HIGH;
    if(h<0x100000UL || h>0xffefffffUL || (h&4095UL)) return 0;
    p->client_detail=PAL_R_CL_ADDRESS;
    if(c<0x100000UL || c>0xffffffffUL-CLIENT_BYTES || (c&3UL)) return 0;
    p->client_detail=PAL_R_CL_CALLBACK;
    if(query_frame && c!=query_frame) return 0;
    p->client_detail=PAL_R_CL_CHANGED;
    if(p->client && (c!=p->client || h!=p->high)) return 0;
    p->client_detail=PAL_R_CL_FIRST_PTE;
    if(!pte(c,PTE_RW,&p->frame_first_pte)) return 0;
    p->client_detail=PAL_R_CL_LAST_PTE;
    if(!pte(c+CLIENT_BYTES-1,PTE_RW,&p->frame_last_pte)) return 0;
    p->client=c; p->high=h;
    p->client_detail=PAL_R_CL_OK;
    return 1;
}
static int snapshot(PAL_RetProbe *p,RG_V86Frame *f)
{
    unsigned i;
    if(!client(p,p->guest,0)) return 0;
    for(i=0;i<8u;++i) f->gpr[i]=get32(p->client+gpr_off[i]);
    for(i=0;i<6u;++i) f->seg[i]=(unsigned)(get32(p->client+seg_off[i])&0xffffUL);
    f->ip=get32(p->client+0x24); f->flags=get32(p->client+0x2c);
    return 1;
}
static int aliases(PAL_RetProbe *p,unsigned long a,unsigned long mask,
                   unsigned long *frame)
{
    unsigned long lo=0,hi=0;
    if(a>=0x100000UL || !p->high || pal_ret_native_current()!=p->guest ||
       !pte(a,mask,&lo) || !pte(p->high+a,mask,&hi) ||
       (lo&PTE_ACCESS)!=(hi&PTE_ACCESS) ||
       (lo&PTE_FRAME)!=(hi&PTE_FRAME)) return 0;
    *frame=hi&PTE_FRAME; return 1;
}
static int fetch(void *cookie,rg_offset a,rg_u8 *v)
{
    PAL_RetProbe *p=cookie;
    unsigned long f;
    if(a<p->code || a-p->code>=PAL_R_CODE_LEN ||
       !aliases(p,a,PTE_USER_PRESENT,&f) || f!=p->code_pfn ||
       f==p->pfn) return 0;
    *v=pal_ret_native_read(p->high+a); return 1;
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
    unsigned long lo=0,hi=0;
    return pal_ret_native_current()==p->guest &&
           observe_pte(PAL_R_LINEAR,&lo) &&
           observe_pte(p->high+PAL_R_LINEAR,&hi) &&
           !(lo&PTE_ACCESS) && !(hi&PTE_ACCESS);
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
static int arm(PAL_RetProbe *p,unsigned long vm,unsigned long cf,unsigned ip,unsigned cs)
{
    RG_V86Frame f;
    unsigned long code=(unsigned long)cs*16UL+ip;
    if(p->state!=PAL_R_READY || !p->live || p->closing ||
       vm!=p->guest || !p->block) return 0;
    p->arm_stage=PAL_R_AS_CLIENT;
    if(!cf) { p->client_detail=PAL_R_CL_CALLBACK; refused(p,PAL_R_REASON_CLIENT); return 0; }
    if(!client(p,vm,cf) || !snapshot(p,&f)) {
        refused(p,PAL_R_REASON_CLIENT); return 0;
    }
    if(f.seg[RG_V86_CS]!=cs) {
        p->client_detail=PAL_R_CL_CS; refused(p,PAL_R_REASON_CLIENT); return 0;
    }
    if(!(f.flags&0x20000UL) || (f.flags&0x10100UL)) {
        p->client_detail=PAL_R_CL_FLAGS; refused(p,PAL_R_REASON_CLIENT); return 0;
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

/* Return 1 only for a safe retry on the owned page OR real retirement.
 * Both aliases remain closed across successful emulated accesses. */
int PAL_LIFE_CALL pal_ret_fault(PAL_RetProbe *p,unsigned long page,unsigned long vm)
{
    RG_V86Frame f,after;
    RG_V86Byte b;
    unsigned long flags,ip,dest;
    unsigned i;
    if(!p || !p->hooked || page!=PAL_R_PAGE || vm!=p->guest ||
       !p->live || p->closing || p->busy || pal_ret_native_current()!=vm ||
       !p->block || !p->high) return 0;
    p->busy=1; ++p->faults;
    if(p->state!=PAL_R_ARMED || p->steps>=2 || !closed(p) ||
       !snapshot(p,&f)) {
        refused(p,PAL_R_REASON_EVENT); p->busy=0; return 0;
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
    f.flags &= ~0x10000UL;
    if(rg_v86_byte_decode(&f,fetch,p,&b)!=RG_V86_DECODE_OK ||
       b.address!=PAL_R_LINEAR+PAL_R_OFFSET ||
       (p->steps?(b.writing || b.reg!=4u || b.length!=5u):
                 (!b.writing || b.value!=0x5a || b.length!=6u))) {
        i=(unsigned)fallback(p,PAL_R_REASON_DECODE); p->busy=0; return (int)i;
    }
    /* Recheck client and state before commit. A late mismatch once the
     * event is consumed is terminal, never another physical retry. */
    if(!snapshot(p,&after) || after.ip!=f.ip || after.flags!=flags ||
       !closed(p)) { p->busy=0; return 0; }
    for(i=0;i<8u;++i) if(after.gpr[i]!=f.gpr[i]) { p->busy=0; return 0; }
    for(i=0;i<6u;++i) if(after.seg[i]!=f.seg[i]) { p->busy=0; return 0; }
    if(b.writing) p->value=b.value;
    rg_v86_byte_retire(&f,&b,(rg_u8)p->value);
    if(!b.writing) {
        dest=p->client+gpr_off[b.reg&3u];
        pal_ret_native_write32(dest,f.gpr[b.reg&3u]);
    }
    if(flags!=f.flags) pal_ret_native_write32(p->client+0x2c,f.flags);
    pal_ret_native_write32(p->client+0x24,f.ip);
    if(!snapshot(p,&after) || after.ip!=f.ip || after.flags!=f.flags ||
       !closed(p)) { refused(p,PAL_R_REASON_PUBLISH); p->busy=0; return 0; }
    for(i=0;i<8u;++i) if(after.gpr[i]!=f.gpr[i]) {
        refused(p,PAL_R_REASON_PUBLISH); p->busy=0; return 0;
    }
    for(i=0;i<6u;++i) if(after.seg[i]!=f.seg[i]) {
        refused(p,PAL_R_REASON_PUBLISH); p->busy=0; return 0;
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
               !observe_pte(p->high+PAL_R_LINEAR,&entry) ||
               !(entry&1UL) || (entry&PTE_FRAME)==p->pfn ||
               (pal_ret_native_current()==vm &&
                (!observe_pte(PAL_R_LINEAR,&low_entry) ||
                 !(low_entry&1UL) || (low_entry&PTE_FRAME)!=(entry&PTE_FRAME)))) {
                refused(p,PAL_R_REASON_TEARDOWN); return PAL_Q_OK;
            }
            p->mapped=0;
        }
    }
    if(msg==PAL_VM_DESTROY && !p->live && !p->mapped && p->block) {
        if(pal_mem_native_free(NULL,p->block)) p->block=0;
        else refused(p,PAL_R_REASON_TEARDOWN);
        /* Never reuse guest or rearm this one-shot session. */
    }
    return PAL_Q_OK;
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
                    a=(p->arm_stage<<16)|p->client_detail; b=p->callback_frame; break;
                case PAL_R_CADDR:
                    a=p->client_candidate; b=p->high_candidate; break;
                case PAL_R_CPTE:
                    a=p->frame_first_pte; b=p->frame_last_pte; break;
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
            if(p->steps==2 && p->faults==2 && p->value==0x5a &&
               client(p,vm,pal_ret_native_frame_address(q)) && closed(p) &&
               pte(p->backing,PTE_RW,&backing_pte) &&
               (backing_pte&PTE_FRAME)==p->pfn && pal_ret_native_read(p->backing+PAL_R_OFFSET)==0x39 && map_back(p))
                p->state=PAL_R_PASS;
            else fallback(p,PAL_R_REASON_FINISH);
        }
    }
    put(&q->eax,PAL_R_REPLY); put(&q->ebx,PAL_R_VERSION);
    put(&q->ecx,cmd==PAL_R_ARM && !armed?PAL_R_REFUSED:
         (vm==p->guest && p->live?low(p->state):PAL_R_UNAVAILABLE));
    put(&q->edx,(unsigned)(p->reason|(p->steps<<8)));
    put(&q->esi,low(p->first_flags>>16));
    put(&q->edi,low(p->last_flags>>16)|(unsigned)((p->faults&255UL)<<8));
    return 1;
}
