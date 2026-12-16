/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_back_probe.h"
#include <limits.h>
#include <stddef.h>

#ifdef __WATCOMC__
typedef char pal_back_layout[(sizeof(PAL_BackProbe)==3544 &&
    sizeof(PAL_Win31BackingVm)==1108 && sizeof(PAL_QueryFrame)==32 &&
    offsetof(PAL_QueryFrame,eax)==28)?1:-1];
#endif

static rg_u8 reject_in(void *c,unsigned port)
{
    PAL_BackProbe *p=c; (void)port; ++p->hardware_calls; return 0;
}
static void reject_out(void *c,unsigned port,rg_u8 value)
{
    PAL_BackProbe *p=c; (void)port; (void)value; ++p->hardware_calls;
}
static int reject_read(void *c,unsigned off,rg_u8 *buf,unsigned count)
{
    PAL_BackProbe *p=c; (void)off; (void)buf; (void)count; ++p->hardware_calls; return 0;
}
static int reject_write(void *c,unsigned off,const rg_u8 *buf,unsigned count)
{
    PAL_BackProbe *p=c; (void)off; (void)buf; (void)count; ++p->hardware_calls; return 0;
}
static int init(PAL_BackProbe *p)
{
    PAL_Win31PageServices svc;
    p->plane_io.ports.cookie=p;
    p->plane_io.ports.in_port=reject_in; p->plane_io.ports.out_port=reject_out;
    p->plane_io.read=reject_read; p->plane_io.write=reject_write;
    p->binding.io=&p->plane_io; p->binding.capacity=PAL_VGA_MEMORY_BYTES;
    svc.cookie=0; svc.allocate=pal_mem_native_allocate; svc.release=pal_mem_native_free;
    return pal_win31_backing_init(&p->backing,p->slots,PAL_BACK_SLOTS,&p->binding,&svc);
}
static unsigned live(const PAL_BackProbe *p)
{
    unsigned i,n=0;
    for(i=0;i<PAL_BACK_SLOTS;++i)
        if(p->slots[i].storage.phase==PAL_VGA_VM_STORAGE_ATTACHED) ++n;
    return n;
}
/* Distinct generation tag at three locations, including the 64KiB
 * boundary and last four bytes. NOT a ready video image. */
static rg_offset marker_offset(unsigned n)
{
    return n==0?0:n==1?65534UL:PAL_VGA_MEMORY_BYTES-4UL;
}
static rg_u8 marker_byte(unsigned long generation,unsigned n,unsigned j)
{
    return (rg_u8)((generation>>(8u*j))^(0x45u+17u*n+13u*j));
}
static int markers(const PAL_Win31BackingVm *v,int write)
{
    const RG_VideoStore *s=&v->storage.store;
    unsigned long gen=v->storage.entry.ref.generation;
    unsigned n,j;
    rg_u8 buf[4];
    for(n=0;n<3;++n) {
        if(write) {
            if(!s->read(s->cookie,marker_offset(n),buf,4)) return 0;
            for(j=0;j<4;++j) {
                if(buf[j]) return 0;
                buf[j]=marker_byte(gen,n,j);
            }
            if(!s->write(s->cookie,marker_offset(n),buf,4)) return 0;
        } else {
            if(!s->read(s->cookie,marker_offset(n),buf,4)) return 0;
            for(j=0;j<4;++j) if(buf[j]!=marker_byte(gen,n,j)) return 0;
        }
    }
    return 1;
}
static int distinct(const PAL_BackProbe *p,unsigned i)
{
    const PAL_Win31BackingVm *v=&p->slots[i];
    unsigned j;
    unsigned long a=(unsigned long)v->pages.linear;
    if(!a || (a&4095UL) || a>ULONG_MAX-(PAL_VGA_MEMORY_BYTES-1UL)) return 0;
    for(j=0;j<PAL_BACK_SLOTS;++j) if(j!=i && p->slots[j].pages.handle) {
        unsigned long b=(unsigned long)p->slots[j].pages.linear;
        if(v->pages.handle==p->slots[j].pages.handle ||
           (a<=b?b-a: a-b)<PAL_VGA_MEMORY_BYTES) return 0;
    }
    return 1;
}
static int tags_valid(const PAL_BackProbe *p)
{
    unsigned i;
    if(!pal_win31_backing_invariant(&p->backing) || p->hardware_calls) return 0;
    for(i=0;i<PAL_BACK_SLOTS;++i) {
        const PAL_Win31BackingVm *v=&p->slots[i];
        if(v->storage.phase==PAL_VGA_VM_STORAGE_ATTACHED &&
           (p->tagged[i]!=v->storage.entry.ref.generation || !distinct(p,i) ||
            !markers(v,0))) return 0;
    }
    return 1;
}
static void new_tags(PAL_BackProbe *p)
{
    unsigned i;
    for(i=0;i<PAL_BACK_SLOTS;++i) {
        PAL_Win31BackingVm *v=&p->slots[i];
        if(v->storage.phase!=PAL_VGA_VM_STORAGE_ATTACHED) p->tagged[i]=0;
        else if(p->tagged[i]!=v->storage.entry.ref.generation) {
            rg_u8 *linear=0;
            unsigned long pages=pal_mem_native_info(0,v->pages.handle,&linear);
            if(pages!=64 || linear!=v->pages.linear || !distinct(p,i) || !markers(v,1)) {
                ++p->faults; continue;
            }
            p->tagged[i]=v->storage.entry.ref.generation;
            ++p->tag_writes;
        }
    }
}
int PAL_LIFE_CALL pal_back_control(PAL_BackProbe *p,unsigned long msg,
                                 unsigned long h,unsigned long queried)
{
    PAL_Win31BackingResult rc;
    unsigned n;
    if(!p) return PAL_Q_OK;
    if(msg==PAL_VM_DEVICE_INIT && !p->installed) {
        p->installed=1;
        if(!init(p) || pal_win31_backing_control(&p->backing,msg,h,queried)!=PAL_BACKING_OK)
            ++p->faults;
        return PAL_Q_INSTALL;
    }
    if(!p->installed || !p->backing.records) return PAL_Q_OK;
    if(msg>PAL_VM_SET_DEVICE_FOCUS || msg==PAL_VM_SET_DEVICE_FOCUS) return PAL_Q_OK;
    if(p->epoch<0xffffUL) ++p->epoch;
    /* No reads or VMM allocation/free calls at critical exit. */
    if(msg==PAL_VM_SYS_CRITICAL_EXIT) {
        (void)pal_win31_backing_control(&p->backing,msg,h,queried);
        return PAL_Q_OK;
    }
    if(msg==PAL_VM_DESTROY || msg==PAL_VM_SYSTEM_EXIT) {
        if(!tags_valid(p)) ++p->faults; else ++p->tag_checks;
    }
    rc=pal_win31_backing_control(&p->backing,msg,h,queried);
    if(rc!=PAL_BACKING_OK) ++p->faults;
    /* Only the two allocation points may invoke size services/tag writes. */
    if(rc==PAL_BACKING_OK && (msg==PAL_VM_INIT_COMPLETE || msg==PAL_VM_CREATE)) new_tags(p);
    n=live(p); if(n>p->peak_live) p->peak_live=n;
    if(msg==PAL_VM_INIT_COMPLETE || msg==PAL_VM_CREATE || msg==PAL_VM_DESTROY ||
       msg==PAL_VM_INIT || msg==PAL_VM_SYS_VM_INIT || msg==PAL_VM_SYSTEM_EXIT) {
        if(!tags_valid(p)) ++p->faults; else ++p->tag_checks;
    }
    return PAL_Q_OK; /* diagnose, never refuse actual Windows VM creation */
}
static unsigned low(unsigned long n) { return (unsigned)(n&0xffffUL); }
static unsigned sat(unsigned long n) { return n>0xffffUL?0xffffu:low(n); }
static void put(unsigned long *v,unsigned x) { *v=(*v&~0xffffUL)|(x&0xffffu); }
int PAL_LIFE_CALL pal_back_reply(const PAL_BackProbe *p,unsigned long h,PAL_QueryFrame *f)
{
    const PAL_Win31Backing *b;
    const PAL_Win31BackingVm *v,*sys;
    unsigned bank,a=0,c=0,d=0;
    if(!p || !p->installed || !f || low(f->eax)!=PAL_B_AX || low(f->ebx)!=PAL_B_BX ||
       low(f->ecx)!=PAL_B_CX || low(f->edx)!=PAL_B_DX || low(f->esi)!=PAL_B_VERSION) return 0;
    bank=low(f->edi);
    if(bank<PAL_B_BANK || bank>=PAL_B_BANK+PAL_B_BANKS) return 0;
    bank-=PAL_B_BANK; b=&p->backing; v=pal_win31_backing_find(b,h);
    sys=pal_win31_backing_find(b,b->system_handle);
    if(bank==0) {
        if(pal_win31_backing_invariant(b)) a|=PAL_B_INVARIANT;
        if(tags_valid(p)) a|=PAL_B_TAGS;
        if(v && v!=sys && v->stage==PAL_OBS_INITIALIZED && !v->suspended) a|=PAL_B_CURRENT_GUEST;
        if(sys && sys->stage==PAL_OBS_INITIALIZED) a|=PAL_B_SYSTEM;
        if(p->epoch>=0xffffUL || p->tag_writes>=0xffffUL || p->tag_checks>=0xffffUL ||
           b->acquired>=0xffffUL || b->freed>=0xffffUL || b->created>=0xffffUL ||
           b->initialized>=0xffffUL || b->destroyed>=0xffffUL || b->stopped>=0xffffUL ||
           b->terminations>=0xffffUL) a|=PAL_B_OVERFLOW;
        c=sat(p->tag_writes); d=sat(p->peak_live);
    } else if(bank==1) { a=sat(b->created); c=sat(b->initialized); d=sat(b->destroyed); }
    else if(bank==2) { a=sat(b->acquired); c=sat(b->freed); d=sat(b->release_pending); }
    else if(bank==3) { a=live(p); c=sat(b->stopped); d=sat(b->terminations); }
    else if(bank==4 && v) {
        a=low(v->storage.entry.ref.generation); c=low(v->storage.entry.ref.generation>>16);
        d=v->stage;
    } else if(bank==5) { a=sat(b->missed); c=sat(b->refused); d=sat(b->alloc_failed); }
    else if(bank==6) { a=sat(p->faults); c=sat(p->hardware_calls+b->unexpected_hardware); d=sat(p->tag_checks); }
    else if(bank==7) { a=low(b->registry.last_generation); c=low(b->registry.last_generation>>16); }
    put(&f->eax,PAL_B_REPLY); put(&f->ebx,PAL_B_VERSION); put(&f->ecx,low(p->epoch));
    put(&f->edx,a); put(&f->esi,c); put(&f->edi,d);
    return 1;
}
