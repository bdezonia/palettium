/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_vm_storage.h"
#include "pal_vmm_alloc.h"
#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct Pool {
    unsigned calls,frees,fail_alloc,fail_free,bad_linear;
    unsigned long pages,handle;
    rg_u8 *memory;
} Pool;
static unsigned long allocate(void *cookie,unsigned long pages,rg_u8 **linear)
{
    Pool *p=cookie;
    ++p->calls; p->pages=pages;
    assert(!p->memory && !p->handle);
    if(p->fail_alloc) return 0;
    p->memory=calloc((size_t)pages,4096u);
    assert(p->memory);
    p->handle=0xfaceUL; /* opaque handle, deliberately not a pointer */
    *linear=p->bad_linear?0:p->memory;
    return p->handle;
}
static int release(void *cookie,unsigned long handle)
{
    Pool *p=cookie;
    assert(handle==p->handle && p->memory);
    ++p->frees;
    if(p->fail_free) return 0;
    free(p->memory);
    p->memory=0; p->handle=0;
    return 1;
}
static rg_u8 in_port(void *c,unsigned p)
{ (void)c; (void)p; abort(); return 0; }
static void out_port(void *c,unsigned p,rg_u8 v)
{ (void)c; (void)p; (void)v; abort(); }
static int aperture_read(void *c,unsigned o,rg_u8 *p,unsigned n)
{ (void)c; (void)o; (void)p; (void)n; abort(); return 0; }
static int aperture_write(void *c,unsigned o,const rg_u8 *p,unsigned n)
{ (void)c; (void)o; (void)p; (void)n; abort(); return 0; }
static int extension_capture(void *c,void *p)
{ (void)c; (void)p; abort(); return 0; }
static int extension_restore(void *c,const void *p)
{ (void)c; (void)p; abort(); return 0; }
static int planes_capture(void *c,const RG_VideoStore *s,rg_u8 *p,unsigned n,
    const PAL_VgaLatchScratch *a,PAL_VgaLatchImage *l)
{ (void)c; (void)s; (void)p; (void)n; (void)a; (void)l; abort(); return 0; }
static int planes_restore(void *c,const RG_VideoStore *s,rg_u8 *p,unsigned n,
    rg_offset a,const PAL_VgaLatchImage *l)
{ (void)c; (void)s; (void)p; (void)n; (void)a; (void)l; abort(); return 0; }
static int hw_write(void *c,void *s)
{ (void)c; (void)s; abort(); return 0; }
static int hw_restore(void *c,const void *s)
{ (void)c; (void)s; abort(); return 0; }
static const RG_VideoOps hw={hw_write,hw_write,hw_restore,0};
static const PAL_VgaPlaneIo io={{0,in_port,out_port},aperture_read,aperture_write};
static const PAL_VgaContextIo base={&io,262144UL,0,0,0,0,0};
static const PAL_VgaContextIo extended={&io,1048576UL,0,extension_capture,
    extension_restore,planes_capture,planes_restore};
static RG_VideoOwner owner;
static RG_VideoVmRegistry registry;
static PAL_VgaVmStorage system_vm,guest_vm,other_vm;
static PAL_Win31PageBlock blocks[3];
static Pool pools[3];
static RG_VideoStoreAllocator allocs[3];
static unsigned extension[2];

static void setup(void)
{
    unsigned k;
    PAL_Win31PageServices services;
    memset(&owner,0,sizeof(owner)); memset(&registry,0,sizeof(registry));
    memset(&system_vm,0,sizeof(system_vm)); memset(&guest_vm,0,sizeof(guest_vm));
    memset(&other_vm,0,sizeof(other_vm));
    memset(blocks,0,sizeof(blocks)); memset(pools,0,sizeof(pools));
    services.allocate=allocate; services.release=release;
    for(k=0;k<3;++k) {
        services.cookie=&pools[k];
        assert(pal_win31_page_allocator(&blocks[k],&services,&allocs[k]));
    }
    assert(rg_video_owner_init(&owner,&hw,0)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&registry,&owner)==RG_VIDEO_OK);
}
static void storage_bytes(RG_VideoStore *s,rg_u8 value)
{
    rg_u8 data[3],out[3];
    data[0]=value; data[1]=(rg_u8)(value+1); data[2]=(rg_u8)(value+2);
    assert(s->write(s->cookie,65535UL,data,3));
    assert(s->read(s->cookie,65535UL,out,3));
    assert(!memcmp(data,out,3));
    assert(s->write(s->cookie,s->capacity-1,data,1));
    assert(s->read(s->cookie,s->capacity-1,out,1) && out[0]==value);
    assert(!s->read(s->cookie,s->capacity,out,1));
    assert(!s->write(s->cookie,s->capacity-1,data,2));
    assert(!s->read(s->cookie,0xffffffffUL,out,1));
    assert(!s->read(s->cookie,0,out,0));
    assert(!s->write(s->cookie,0,0,1));
#if UINT_MAX > 65535UL
    assert(!s->read(s->cookie,0,out,65536u));
#endif
}
static void lifecycle(void)
{
    RG_VideoVmRef a,b,c;
    rg_u8 n;
    setup();
    assert(pal_vga_vm_storage_create(&system_vm,&registry,&base,0,&allocs[0],11,1)==PAL_VGA_VM_STORAGE_OK);
    a=system_vm.entry.ref;
    assert(pools[0].pages==64 && system_vm.slot.storage==&system_vm.image);
    assert(!system_vm.image.valid && !system_vm.slot.saved);
    assert(rg_video_vm_ready(&registry,a)==RG_VIDEO_NO_SNAPSHOT);
    assert(!rg_video_vm_guest(&registry,a) && !rg_video_vm_physical(&registry,a));
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_NOT_READY);
    assert(pal_vga_vm_storage_create(&guest_vm,&registry,&extended,&extension[0],&allocs[1],22,0)==PAL_VGA_VM_STORAGE_OK);
    b=guest_vm.entry.ref;
    assert(pools[1].pages==256 && b.generation>a.generation);
    assert(system_vm.store.cookie!=guest_vm.store.cookie);
    assert(!guest_vm.image.valid && guest_vm.image.extra==&extension[0]);
    storage_bytes(&system_vm.store,0x5a);
    assert(guest_vm.store.read(guest_vm.store.cookie,65535UL,&n,1) && n==0);
    storage_bytes(&guest_vm.store,0x72);
    assert(system_vm.store.read(system_vm.store.cookie,65535UL,&n,1) && n==0x5a);
    puts("PASS: independent 256KiB and 1MiB allocations, cross-64KiB and exact-tail bounds");

    /* Synthetic complete image structure; this is NOT native capture. */
    system_vm.image.valid=1; system_vm.image.regs.valid=1;
    system_vm.image.latches.valid=1;
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_NOT_READY);
    system_vm.image.access.known=PAL_VGA_KNOWN_ALL;
    system_vm.image.access.attr_index=1;
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_NOT_READY);
    system_vm.image.access.attr_index=0;
    system_vm.image.scratch_address=65536UL;
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_NOT_READY);
    system_vm.image.scratch_address=0;
    system_vm.image.store=&guest_vm.store;
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_NOT_READY);
    system_vm.image.store=&system_vm.store;
    assert(pal_vga_vm_storage_publish(&system_vm,b)==PAL_VGA_VM_STORAGE_INVALID);
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_OK);
    assert(pal_vga_vm_storage_publish(&system_vm,a)==PAL_VGA_VM_STORAGE_INVALID);
    assert(!rg_video_vm_guest(&registry,a));
    assert(rg_video_vm_ready(&registry,a)==RG_VIDEO_OK);
    assert(rg_video_vm_guest(&registry,a)==&system_vm.slot);
    assert(!rg_video_vm_physical(&registry,a) && !owner.current);
    assert(pal_vga_guest_vm_bind_ibm(&system_vm.guest,&system_vm.slot,
                                    &system_vm.image,&base));
    assert(rg_video_vm_stop(&registry,a)==RG_VIDEO_OK);
    assert(pal_vga_vm_storage_destroy(&system_vm,a)==PAL_VGA_VM_STORAGE_INVALID);
    pal_vga_guest_vm_unbind(&system_vm.guest);
    assert(pal_vga_vm_storage_destroy(&system_vm,a)==PAL_VGA_VM_STORAGE_REGISTRY_REFUSED);
    assert(!pools[0].frees);
    puts("PASS: allocation, initial publication, readiness and ownership are separate; system-last and binding gates");

    assert(pal_vga_vm_storage_destroy(&guest_vm,b)==PAL_VGA_VM_STORAGE_REGISTRY_REFUSED);
    assert(rg_video_vm_stop(&registry,b)==RG_VIDEO_OK);
    pools[1].fail_free=1;
    assert(pal_vga_vm_storage_destroy(&guest_vm,b)==PAL_VGA_VM_STORAGE_RELEASE_PENDING);
    assert(!rg_video_vm_resolve(&registry,b) && guest_vm.phase==PAL_VGA_VM_STORAGE_PENDING);
    assert(blocks[1].handle && pools[1].memory && !guest_vm.image.valid);
    assert(pal_vga_vm_storage_create(&guest_vm,&registry,&extended,&extension[0],&allocs[1],22,0)==PAL_VGA_VM_STORAGE_INVALID);
    assert(pal_vga_vm_storage_retry(&guest_vm)==PAL_VGA_VM_STORAGE_RELEASE_PENDING);
    assert(pal_vga_vm_storage_create(&other_vm,&registry,&extended,&extension[1],&allocs[2],22,0)==PAL_VGA_VM_STORAGE_REGISTRY_REFUSED); /* stopped system blocks new guest */
    pools[1].fail_free=0;
    assert(pal_vga_vm_storage_retry(&guest_vm)==PAL_VGA_VM_STORAGE_OK);
    assert(!blocks[1].handle && !pools[1].memory);
    assert(pal_vga_vm_storage_destroy(&system_vm,a)==PAL_VGA_VM_STORAGE_OK);
    assert(!registry.head && !owner.current);
    assert(pal_vga_vm_storage_create(&system_vm,&registry,&base,0,&allocs[0],11,1)==PAL_VGA_VM_STORAGE_OK);
    c=system_vm.entry.ref;
    assert(c.generation>b.generation);
    assert(pal_vga_vm_storage_destroy(&system_vm,a)==PAL_VGA_VM_STORAGE_INVALID);
    assert(rg_video_vm_stop(&registry,c)==RG_VIDEO_OK);
    assert(pal_vga_vm_storage_destroy(&system_vm,c)==PAL_VGA_VM_STORAGE_OK);
    puts("PASS: failed free quarantined after detach, explicit retry, stale generation refused");
}
static void failures(void)
{
    RG_VideoVmRef a,b,c;
    RG_VideoStore store;
    setup();
    memset(&store,0,sizeof(store));
    assert(!allocs[0].acquire(allocs[0].cookie,1,&store));
    assert(!allocs[0].acquire(allocs[0].cookie,0,&store));
    assert(!allocs[0].acquire(allocs[0].cookie,0xffffffffUL,&store));
    assert(!pools[0].calls);
    assert(pal_vga_vm_storage_create(&system_vm,&registry,&extended,0,&allocs[0],11,1)==PAL_VGA_VM_STORAGE_INVALID);
    pools[0].fail_alloc=1;
    assert(pal_vga_vm_storage_create(&system_vm,&registry,&base,0,&allocs[0],11,1)==PAL_VGA_VM_STORAGE_ALLOC_FAILED);
    assert(!registry.head && !pools[0].frees);
    pools[0].fail_alloc=0; pools[0].bad_linear=1; pools[0].fail_free=1;
    assert(pal_vga_vm_storage_create(&system_vm,&registry,&base,0,&allocs[0],11,1)==PAL_VGA_VM_STORAGE_RELEASE_PENDING);
    assert(!registry.head && blocks[0].handle && !blocks[0].linear);
    assert(!allocs[0].release(allocs[0].cookie,&store));
    pools[0].fail_free=0; pools[0].bad_linear=0;
    assert(pal_vga_vm_storage_retry(&system_vm)==PAL_VGA_VM_STORAGE_OK);
    assert(pal_vga_vm_storage_create(&system_vm,&registry,&base,0,&allocs[0],11,1)==PAL_VGA_VM_STORAGE_OK);
    a=system_vm.entry.ref;
    assert(!allocs[0].acquire(allocs[0].cookie,4096UL,&store));
    pools[1].fail_free=1;
    assert(pal_vga_vm_storage_create(&guest_vm,&registry,&base,0,&allocs[1],11,0)==PAL_VGA_VM_STORAGE_RELEASE_PENDING);
    assert(registry.head==&system_vm.entry && registry.last_generation==a.generation);
    assert(!guest_vm.slot.owner && !guest_vm.entry.ref.generation);
    pools[1].fail_free=0;
    assert(pal_vga_vm_storage_retry(&guest_vm)==PAL_VGA_VM_STORAGE_OK);
    assert(pal_vga_vm_storage_create(&guest_vm,&registry,&base,0,&allocs[1],22,0)==PAL_VGA_VM_STORAGE_OK);
    b=guest_vm.entry.ref;
    assert(rg_video_vm_stop(&registry,b)==RG_VIDEO_OK);
    pools[1].fail_free=1;
    assert(pal_vga_vm_storage_destroy(&guest_vm,b)==PAL_VGA_VM_STORAGE_RELEASE_PENDING);
    assert(pal_vga_vm_storage_create(&other_vm,&registry,&base,0,&allocs[2],22,0)==PAL_VGA_VM_STORAGE_OK);
    c=other_vm.entry.ref;
    assert(c.generation>b.generation && c.handle==b.handle);
    pools[1].fail_free=0;
    assert(pal_vga_vm_storage_retry(&guest_vm)==PAL_VGA_VM_STORAGE_OK);
    assert(rg_video_vm_resolve(&registry,c)==&other_vm.entry && pools[2].memory);
    assert(pal_vga_vm_storage_destroy(&other_vm,b)==PAL_VGA_VM_STORAGE_INVALID);
    assert(rg_video_vm_stop(&registry,c)==RG_VIDEO_OK);
    assert(pal_vga_vm_storage_destroy(&other_vm,c)==PAL_VGA_VM_STORAGE_OK);
    assert(rg_video_vm_stop(&registry,a)==RG_VIDEO_OK);
    assert(pal_vga_vm_storage_destroy(&system_vm,a)==PAL_VGA_VM_STORAGE_OK);
    assert(!pools[0].memory && !pools[1].memory && !pools[2].memory);
    puts("PASS: malformed allocation, failed rollback, duplicate handle and invalid page request");
    puts("PASS: reused native handle remains intact while old allocation retirement is retried");
}
int main(void)
{
    lifecycle(); failures();
    puts("PASS: shared VGA VM backing lifecycle and Win386 flat page provider; zero hardware calls");
    return 0;
}
