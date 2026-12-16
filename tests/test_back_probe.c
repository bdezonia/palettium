/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_back_probe.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Mock {
    unsigned long handle,pages;
    rg_u8 *raw,*linear;
} Mock;
static Mock blocks[8];
static unsigned calls,infos,frees,fail_alloc,fail_free,bad_linear,bad_info,duplicate;
static unsigned long next_handle;
static PAL_BackProbe state;
static Mock *find_block(unsigned long h)
{
    unsigned i;
    for(i=0;i<8;++i) if(blocks[i].handle==h && h) return &blocks[i];
    abort(); return 0;
}
unsigned long PAL_LIFE_CALL pal_mem_native_allocate(void *c,unsigned long pages,rg_u8 **addr)
{
    unsigned i;
    Mock *m;
    (void)c; ++calls;
    assert(pages==64 || pages==256);
    if(fail_alloc) return 0;
    if(duplicate) {
        *addr=blocks[0].linear; return blocks[0].handle;
    }
    for(i=0;i<8 && blocks[i].handle;++i) {}
    assert(i<8); m=&blocks[i];
    m->raw=malloc((size_t)pages*4096u+4095u); assert(m->raw);
    m->linear=(rg_u8 *)(((unsigned long)m->raw+4095UL)&~4095UL);
    memset(m->linear,0,(size_t)pages*4096u);
    m->handle=++next_handle; m->pages=pages; *addr=bad_linear?0:m->linear;
    return m->handle;
}
unsigned long PAL_LIFE_CALL pal_mem_native_info(void *c,unsigned long h,rg_u8 **addr)
{
    Mock *m=find_block(h);
    (void)c; ++infos; *addr=m->linear; return m->pages+(bad_info?1:0);
}
int PAL_LIFE_CALL pal_mem_native_free(void *c,unsigned long h)
{
    Mock *m=find_block(h);
    (void)c; ++frees;
    if(fail_free) return 0;
    free(m->raw); memset(m,0,sizeof(*m)); return 1;
}
static void reset(void)
{
    unsigned i;
    for(i=0;i<8;++i) assert(!blocks[i].handle);
    memset(&state,0,sizeof(state));
    calls=infos=frees=fail_alloc=fail_free=bad_linear=bad_info=duplicate=0; next_handle=100;
}
#define SYS 1000UL
#define A 2000UL
#define B 3000UL
static void ctl(unsigned msg,unsigned long h)
{
    int rc=pal_back_control(&state,msg,h,msg==PAL_VM_DEVICE_INIT?SYS:0);
    assert(rc==(msg==PAL_VM_DEVICE_INIT?PAL_Q_INSTALL:PAL_Q_OK));
}
static void bootstrap(void)
{
    ctl(PAL_VM_SYS_CRITICAL_INIT,0);
    ctl(PAL_VM_DEVICE_INIT,SYS); assert(!calls);
    ctl(PAL_VM_RESUME,SYS); assert(!calls && !state.faults);
    ctl(PAL_VM_INIT_COMPLETE,0); assert(calls==1);
    ctl(PAL_VM_SYS_VM_INIT,SYS);
}
static void guest(unsigned long h)
{
    ctl(PAL_VM_CREATE,h);
    ctl(PAL_VM_RESUME,h); /* known v0235 early notice */
    ctl(PAL_VM_CRITICAL_INIT,h);
    ctl(PAL_VM_INIT,h);
}
static void destroy(unsigned long h)
{
    ctl(PAL_VM_TERMINATE,h);
    ctl(PAL_VM_SUSPEND,h); /* known v0235 late notice */
    ctl(PAL_VM_NOT_EXECUTABLE,h);
    ctl(PAL_VM_DESTROY,h);
}
static void exit_all(void)
{
    unsigned count;
    ctl(PAL_VM_SYS_VM_TERMINATE,SYS);
    ctl(PAL_VM_SYSTEM_EXIT,0);
    count=frees;
    ctl(PAL_VM_SYS_CRITICAL_EXIT,0);
    assert(frees==count && !state.backing.registry.head && !state.backing.release_pending);
}
static void reply(unsigned i,unsigned long h,PAL_QueryFrame *f)
{
    memset(f,0,sizeof(*f));
    f->eax=0x12340000UL|PAL_B_AX; f->ebx=PAL_B_BX; f->ecx=PAL_B_CX;
    f->edx=PAL_B_DX; f->esi=PAL_B_VERSION; f->edi=PAL_B_BANK+i;
    assert(pal_back_reply(&state,h,f));
    assert(f->eax==(0x12340000UL|PAL_B_REPLY) && f->ebx==PAL_B_VERSION);
    assert(f->ecx==state.epoch);
}
static void regular(void)
{
    const PAL_Win31BackingVm *v;
    RG_VideoVmRef old,other;
    unsigned long native;
    PAL_QueryFrame f;
    reset(); bootstrap(); guest(A); guest(B);
    assert(state.backing.created==2 && state.backing.initialized==2 && state.peak_live==3);
    assert(calls==3 && infos==3 && state.tag_writes==3);
    v=pal_win31_backing_find(&state.backing,A); old=v->storage.entry.ref;
    v=pal_win31_backing_find(&state.backing,B); other=v->storage.entry.ref; native=v->pages.handle;
    assert(!rg_video_vm_guest(&state.backing.registry,other) &&
           !rg_video_vm_physical(&state.backing.registry,other));
    destroy(A);
    assert(!pal_win31_backing_find(&state.backing,A) && frees==1);
    v=pal_win31_backing_find(&state.backing,B);
    assert(v->pages.handle==native && v->storage.entry.ref.generation==other.generation);
    reply(0,B,&f); assert(f.edx==PAL_B_ALL && f.esi==3 && f.edi==3);
    reply(1,B,&f); assert(f.edx==2 && f.esi==2 && f.edi==1);
    reply(2,B,&f); assert(f.edx==3 && f.esi==1 && f.edi==0);
    reply(4,B,&f); assert(f.edx==3 && f.edi==PAL_OBS_INITIALIZED);
    assert(!state.faults && pal_win31_backing_invariant(&state.backing));
    guest(A);
    v=pal_win31_backing_find(&state.backing,A);
    assert(v->storage.entry.ref.generation>other.generation &&
           !rg_video_vm_resolve(&state.backing.registry,old));
    destroy(A); destroy(B); exit_all();
    assert(calls==4 && frees==4 && state.backing.acquired==state.backing.freed && !state.faults);
    puts("PASS: actual registry/store composition, generation-tagged concurrent guests, survivor and handle reuse");
}
static void failures(void)
{
    const PAL_Win31BackingVm *v;
    RG_VideoVmRef old;
    unsigned n;
    reset(); bootstrap(); guest(A);
    old=pal_win31_backing_find(&state.backing,A)->storage.entry.ref;
    fail_free=1; destroy(A);
    assert(state.backing.release_pending==1 && !pal_win31_backing_find(&state.backing,A));
    assert(pal_win31_backing_invariant(&state.backing));
    fail_free=0; guest(A); /* new slot, old lease quarantined */
    v=pal_win31_backing_find(&state.backing,A);
    assert(v->storage.entry.ref.generation>old.generation && state.backing.release_pending==1);
    assert(pal_win31_backing_retry(&state.backing)==PAL_BACKING_OK &&
           !state.backing.release_pending && pal_win31_backing_find(&state.backing,A)==v);
    destroy(A); exit_all();
    puts("PASS: failed free detaches exact generation, pending lease retry cannot affect reused handle");

    reset(); bootstrap(); fail_alloc=1; ctl(PAL_VM_CREATE,A);
    assert(state.backing.alloc_failed==1 && !pal_win31_backing_find(&state.backing,A));
    fail_alloc=0; guest(A); guest(B);
    n=calls; ctl(PAL_VM_CREATE,4000); assert(calls==n);
    assert(state.backing.refused==2 && state.backing.registry.last_generation==3);
    destroy(A); destroy(B); exit_all();
    puts("PASS: allocation failure and pool exhaustion do not grant video, allocate or evict surviving records");

    reset(); bootstrap(); bad_linear=1; fail_free=1; ctl(PAL_VM_CREATE,A);
    assert(state.backing.release_pending==1 && !pal_win31_backing_find(&state.backing,A));
    assert(pal_win31_backing_invariant(&state.backing));
    fail_free=0; bad_linear=0;
    assert(pal_win31_backing_retry(&state.backing)==PAL_BACKING_OK);
    guest(A); destroy(A); exit_all();
    puts("PASS: malformed allocation rollback pending record can be retried without a native VM identity");

    reset(); bootstrap(); bad_info=1; guest(A);
    assert(state.faults && state.tag_writes==1);
    destroy(A); exit_all();
    puts("PASS: VMM size disagreement fails evidence and prevents marker write");
}
static void critical_and_duplicate(void)
{
    unsigned n,i;
    reset(); bootstrap(); guest(A);
    n=frees; ctl(PAL_VM_SYS_CRITICAL_EXIT,0);
    assert(frees==n && state.backing.registry.head);
    assert(pal_win31_backing_retry(&state.backing)==PAL_BACKING_INVALID);
    /* Host harness teardown only: critical exit must not call services. */
    for(i=0;i<8;++i) if(blocks[i].handle) { free(blocks[i].raw); memset(&blocks[i],0,sizeof(blocks[i])); }
    reset(); bootstrap(); duplicate=1; ctl(PAL_VM_CREATE,A); duplicate=0;
    assert(state.faults && !pal_win31_backing_invariant(&state.backing));
    n=frees; ctl(PAL_VM_SYSTEM_EXIT,0);
    assert(frees==n && pal_win31_backing_retry(&state.backing)==PAL_BACKING_BUSY);
    for(i=0;i<8;++i) if(blocks[i].handle) { free(blocks[i].raw); memset(&blocks[i],0,sizeof(blocks[i])); }
    puts("PASS: critical-exit no memory services and ambiguous duplicate handles never double-freed");
}
/* Controller itself is not limited to three diagnostic VGA records. */
static rg_u8 no_in(void *c,unsigned port) { (void)c; (void)port; abort(); return 0; }
static void no_out(void *c,unsigned port,rg_u8 v) { (void)c; (void)port; (void)v; abort(); }
static int no_read(void *c,unsigned o,rg_u8 *p,unsigned n)
{ (void)c; (void)o; (void)p; (void)n; abort(); return 0; }
static int no_write(void *c,unsigned o,const rg_u8 *p,unsigned n)
{ (void)c; (void)o; (void)p; (void)n; abort(); return 0; }
static int no_extra(void *c,void *p) { (void)c; (void)p; abort(); return 0; }
static int no_extra_restore(void *c,const void *p) { (void)c; (void)p; abort(); return 0; }
static int no_planes(void *c,const RG_VideoStore *s,rg_u8 *p,unsigned n,
                     const PAL_VgaLatchScratch *a,PAL_VgaLatchImage *l)
{ (void)c; (void)s; (void)p; (void)n; (void)a; (void)l; abort(); return 0; }
static int no_planes_restore(void *c,const RG_VideoStore *s,rg_u8 *p,unsigned n,
                     rg_offset a,const PAL_VgaLatchImage *l)
{ (void)c; (void)s; (void)p; (void)n; (void)a; (void)l; abort(); return 0; }
static void extended(void)
{
    static PAL_Win31Backing b;
    static PAL_Win31BackingVm r[4];
    static unsigned extras[4];
    static const PAL_VgaPlaneIo io={{0,no_in,no_out},no_read,no_write};
    static const PAL_VgaContextIo binding={&io,1048576UL,0,no_extra,no_extra_restore,
                                          no_planes,no_planes_restore};
    PAL_Win31PageServices svc;
    unsigned i;
    reset();
    svc.cookie=0; svc.allocate=pal_mem_native_allocate; svc.release=pal_mem_native_free;
    for(i=0;i<4;++i) r[i].extra=&extras[i];
    assert(pal_win31_backing_init(&b,r,4,&binding,&svc));
    assert(pal_win31_backing_control(&b,PAL_VM_DEVICE_INIT,SYS,SYS)==PAL_BACKING_OK);
    assert(pal_win31_backing_control(&b,PAL_VM_INIT_COMPLETE,0,0)==PAL_BACKING_OK);
    assert(pal_win31_backing_control(&b,PAL_VM_SYS_VM_INIT,SYS,0)==PAL_BACKING_OK);
    for(i=0;i<3;++i) {
        unsigned long h=2000UL+i;
        const PAL_Win31BackingVm *v;
        assert(pal_win31_backing_control(&b,PAL_VM_CREATE,h,0)==PAL_BACKING_OK);
        v=pal_win31_backing_find(&b,h);
        assert(v && v->storage.store.capacity==1048576UL && v->storage.image.extra==&extras[i+1]);
    }
    assert(calls==4 && b.acquired==4 && pal_win31_backing_invariant(&b));
    assert(pal_win31_backing_control(&b,PAL_VM_SYSTEM_EXIT,0,0)==PAL_BACKING_OK);
    assert(frees==4 && !b.registry.head);
    puts("PASS: same backing controller supplies four independent 1MiB extended contexts with distinct extension storage");
}
int main(void)
{
    regular(); failures(); critical_and_duplicate(); extended();
    return 0;
}
