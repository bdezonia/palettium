/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_mem_probe.h"
#include <stddef.h>
#include <limits.h>

#ifdef __WATCOMC__
typedef char pal_mem_state_size[(sizeof(PAL_MemProbe)==164 &&
    offsetof(PAL_MemProbe,slots)==52 && sizeof(PAL_MemSlot)==56 &&
    sizeof(PAL_QueryFrame)==32 && offsetof(PAL_QueryFrame,eax)==28)?1:-1];
#endif

#define CHUNK 128u
#define CAP_A 262144UL
#define CAP_B 1048576UL

static void fault(PAL_MemProbe *p,unsigned code,unsigned block,rg_offset offset)
{
    if(!p->error) {
        p->error=code; p->failed_block=block; p->failed_offset=offset;
    }
}
static int duplicate(const PAL_MemProbe *p)
{
    return p->slots[0].block.handle &&
           p->slots[0].block.handle==p->slots[1].block.handle;
}
/* Duplicate handles would violate the provider contract. Quarantine both
 * rather than risking a double free of an ambiguous lease. */
static void retire(PAL_MemProbe *p)
{
    unsigned i;
    if(duplicate(p)) { fault(p,PAL_M_ALIAS,0,0); return; }
    for(i=2;i>0;--i) {
        PAL_MemSlot *s=&p->slots[i-1];
        if(s->block.handle) {
            if(s->allocator.release(s->allocator.cookie,&s->store)) {
                ++p->freed; --p->pending;
            } else fault(p,PAL_M_FREE,i,0);
        }
    }
}
static int acquire(PAL_MemProbe *p,unsigned i,rg_offset capacity)
{
    PAL_Win31PageServices services;
    PAL_MemSlot *s=&p->slots[i];
    rg_u8 *addr=0;
    unsigned long start;
    services.cookie=0;
    services.allocate=pal_mem_native_allocate;
    services.release=pal_mem_native_free;
    if(!pal_win31_page_allocator(&s->block,&services,&s->allocator) ||
       !s->allocator.acquire(s->allocator.cookie,capacity,&s->store)) {
        fault(p,PAL_M_ALLOC,i+1,0); return 0;
    }
    ++p->acquired; ++p->pending;
    if(duplicate(p)) { fault(p,PAL_M_ALIAS,0,0); return 0; }
    p->pages[i]=pal_mem_native_info(0,s->block.handle,&addr);
    start=(unsigned long)s->block.linear;
    if(!addr || addr!=s->block.linear || p->pages[i]!=capacity/4096UL ||
       s->store.capacity!=capacity || (start&4095UL) ||
       start>ULONG_MAX-(capacity-1UL)) {
        fault(p,PAL_M_SIZE,i+1,0); return 0;
    }
    return 1;
}
static int overlap(const PAL_MemProbe *p)
{
    unsigned long a=(unsigned long)p->slots[0].block.linear;
    unsigned long b=(unsigned long)p->slots[1].block.linear;
    return a<=b?b-a<CAP_A:a-b<CAP_B;
}
static rg_u8 pattern(rg_offset off,unsigned i)
{
    return (rg_u8)(off^(off>>8)^(off>>16)^(i?0xa5u:0x5au));
}
/* Complete zero check, distinct full patterns written to BOTH live
 * stores before either is verified. Modest stack, bounded transfer. */
static int scan(PAL_MemProbe *p,unsigned i,unsigned phase)
{
    RG_VideoStore *s=&p->slots[i].store;
    rg_u8 buf[CHUNK];
    rg_offset off;
    unsigned j;
    for(off=0;off<s->capacity;off+=CHUNK) {
        if(phase==1) {
            for(j=0;j<CHUNK;++j) buf[j]=pattern(off+j,i);
            if(!s->write(s->cookie,off,buf,CHUNK)) {
                fault(p,PAL_M_WRITE,i+1,off); return 0;
            }
        } else {
            if(!s->read(s->cookie,off,buf,CHUNK)) {
                fault(p,PAL_M_READ,i+1,off); return 0;
            }
            for(j=0;j<CHUNK;++j) {
                if(buf[j]!=(phase==0?0:pattern(off+j,i))) {
                    fault(p,phase==0?PAL_M_NOT_ZERO:PAL_M_MISMATCH,i+1,off+j);
                    return 0;
                }
            }
            if(phase==2) p->verified+=CHUNK;
        }
    }
    return 1;
}
static int bounds(PAL_MemProbe *p,unsigned i)
{
    RG_VideoStore *s=&p->slots[i].store;
    rg_u8 b[4];
    unsigned j;
    for(j=0;j<4;++j) b[j]=(rg_u8)(0xc0u+j+i);
    if(s->read(s->cookie,s->capacity,b,1) ||
       s->write(s->cookie,s->capacity-1,b,2) ||
       s->read(s->cookie,0xffffffffUL,b,1) ||
       s->read(s->cookie,0,b,0) ||
       !s->write(s->cookie,65534UL,b,4)) {
        fault(p,PAL_M_RANGE,i+1,65534UL); return 0;
    }
    for(j=0;j<4;++j) b[j]=0;
    if(!s->read(s->cookie,65534UL,b,4)) {
        fault(p,PAL_M_RANGE,i+1,65534UL); return 0;
    }
    for(j=0;j<4;++j) if(b[j]!=(rg_u8)(0xc0u+j+i)) {
        fault(p,PAL_M_RANGE,i+1,65534UL+j); return 0;
    }
    return 1;
}
static void run(PAL_MemProbe *p)
{
    p->runs=1; p->status=PAL_M_RUNNING;
    if(acquire(p,0,CAP_A) && acquire(p,1,CAP_B)) {
        if(overlap(p)) fault(p,PAL_M_ALIAS,0,0);
        else {
            p->checks|=PAL_M_INFO;
            if(scan(p,0,0) && scan(p,1,0)) {
                p->checks|=PAL_M_ZERO;
                if(bounds(p,0) && bounds(p,1)) {
                    p->checks|=PAL_M_BOUNDS;
                    if(scan(p,0,1) && scan(p,1,1) &&
                       scan(p,0,2) && scan(p,1,2)) p->checks|=PAL_M_PATTERN;
                }
            }
        }
    }
    retire(p);
    p->status=(!p->error && p->checks==PAL_M_ALL && p->acquired==2 &&
               p->freed==2 && !p->pending && p->verified==PAL_M_BYTES)?
              PAL_M_PASS:PAL_M_FAIL;
}

int PAL_LIFE_CALL pal_mem_control(PAL_MemProbe *p,unsigned long msg,
                                unsigned long h,unsigned long queried)
{
    (void)h; (void)queried;
    if(!p) return PAL_Q_OK;
    if(msg==1 && !p->installed) { p->installed=1; return PAL_Q_INSTALL; }
    /* Init_Complete only, no allocation in V86 query or VM notifications.
     * Report failures without making Windows initialization fail. */
    if(msg==2 && p->installed && !p->runs) run(p);
    if(msg==5 && p->installed && p->status==PAL_M_FAIL && p->pending)
        retire(p); /* noncritical System_Exit only; never during critical exit */
    return PAL_Q_OK;
}
static unsigned low(unsigned long n) { return (unsigned)(n&0xffffUL); }
static void put(unsigned long *v,unsigned x) { *v=(*v&~0xffffUL)|(x&0xffffu); }
int PAL_LIFE_CALL pal_mem_reply(const PAL_MemProbe *p,unsigned long h,PAL_QueryFrame *f)
{
    unsigned bank,a=0,b=0,c=0;
    (void)h;
    if(!p || !p->installed || !f ||
       low(f->eax)!=PAL_M_AX || low(f->ebx)!=PAL_M_BX ||
       low(f->ecx)!=PAL_M_CX || low(f->edx)!=PAL_M_DX ||
       low(f->esi)!=PAL_M_VERSION) return 0;
    bank=low(f->edi);
    if(bank<PAL_M_BANK || bank>=PAL_M_BANK+PAL_M_BANKS) return 0;
    bank-=PAL_M_BANK;
    if(bank==0) { a=low(p->status); b=low(p->checks); c=low(p->runs); }
    else if(bank==1) { a=low(p->acquired); b=low(p->freed); c=low(p->pending); }
    else if(bank==2) { a=low(p->pages[0]); b=low(p->pages[1]); c=low(p->error); }
    else if(bank==3) { a=low(p->failed_block); b=low(p->failed_offset); c=low(p->failed_offset>>16); }
    else { a=low(p->verified); b=low(p->verified>>16); }
    put(&f->eax,PAL_M_REPLY); put(&f->ebx,PAL_M_VERSION);
    put(&f->ecx,bank); put(&f->edx,a); put(&f->esi,b); put(&f->edi,c);
    return 1;
}
