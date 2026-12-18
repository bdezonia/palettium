/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_v86_client.h"
#include <limits.h>

#define V86_PTE_FRAME 0xfffff000UL
#define V86_PTE_ACCESS 7UL
#define V86_PTE_RW 3UL
#define V86_CLIENT_BYTES 0x48UL
/* Actual Win3.1 layout qualified by v0272 PALRET. Do not interpret
 * the push-all placeholder, error, alternate frame or padding. */
static const unsigned gpr_off[8]={0x1c,0x18,0x14,0x10,0x30,0x08,0x04,0x00};
static const unsigned seg_off[6]={0x38,0x28,0x34,0x3c,0x40,0x44};

static int io_ok(const PAL_Win31V86Io *io)
{
    return io && io->current && io->locate && io->pte && io->read && io->write32;
}
int pal_win31_v86_pte(const PAL_Win31V86Io *io,unsigned long a,unsigned long *v)
{
    if(!io || !io->pte || !v) return 0;
#if ULONG_MAX > 0xffffffffUL
    if(a>0xffffffffUL) return 0;
#endif
    *v=0xffffffffUL;
    if(!io->pte(a,v) || *v==0xffffffffUL) return 0;
#if ULONG_MAX > 0xffffffffUL
    if(*v>0xffffffffUL) return 0;
#endif
    return 1;
}
static int pte(const PAL_Win31V86Io *io,unsigned long a,unsigned long mask,unsigned long *v)
{
    return pal_win31_v86_pte(io,a,v) && (*v&mask)==mask;
}
int pal_win31_v86_bind(const PAL_Win31V86Io *io,PAL_Win31V86Client *s,
                     unsigned long vm,unsigned long callback)
{
    unsigned long h=0,c;
    if(!s) return 0;
    s->detail=PAL_V86_CLIENT_CONTEXT;
    if(!io_ok(io) || !vm || (s->vm && s->vm!=vm) || io->current()!=vm) return 0;
#if ULONG_MAX > 0xffffffffUL
    if(vm>0xffffffffUL) return 0;
#endif
    c=io->locate(vm,&h);
    s->candidate=c; s->high_candidate=h;
    if(callback) s->callback_frame=callback;
    s->first_pte=s->last_pte=0xffffffffUL;
    s->detail=PAL_V86_CLIENT_HIGH;
    if(h<0x100000UL || h>0xffefffffUL || (h&4095UL)) return 0;
    s->detail=PAL_V86_CLIENT_ADDRESS;
    if(c<0x100000UL || c>0xffffffffUL-V86_CLIENT_BYTES || (c&3UL)) return 0;
    s->detail=PAL_V86_CLIENT_CALLBACK;
    if(callback && c!=callback) return 0;
    s->detail=PAL_V86_CLIENT_CHANGED;
    if(s->frame && (c!=s->frame || h!=s->high)) return 0;
    s->detail=PAL_V86_CLIENT_FIRST_PTE;
    if(!pte(io,c,V86_PTE_RW,&s->first_pte)) return 0;
    s->detail=PAL_V86_CLIENT_LAST_PTE;
    if(!pte(io,c+V86_CLIENT_BYTES-1,V86_PTE_RW,&s->last_pte)) return 0;
    s->vm=vm; s->frame=c; s->high=h;
    s->detail=PAL_V86_CLIENT_OK;
    return 1;
}
static unsigned long get32(const PAL_Win31V86Io *io,unsigned long a)
{
    unsigned i;
    unsigned long v=0;
    for(i=0;i<4u;++i) v|=(unsigned long)io->read(a+i)<<(8u*i);
    return v;
}
int pal_win31_v86_snapshot(const PAL_Win31V86Io *io,PAL_Win31V86Client *s,
                          unsigned long vm,RG_V86Frame *f)
{
    unsigned i;
    if(!f || !pal_win31_v86_bind(io,s,vm,0)) return 0;
    for(i=0;i<8u;++i) f->gpr[i]=get32(io,s->frame+gpr_off[i]);
    for(i=0;i<6u;++i) f->seg[i]=(unsigned)(get32(io,s->frame+seg_off[i])&0xffffUL);
    f->ip=get32(io,s->frame+0x24); f->flags=get32(io,s->frame+0x2c);
    return 1;
}
static int current(const PAL_Win31V86Io *io,const PAL_Win31V86Client *s)
{
    return io_ok(io) && s && s->vm && s->frame && s->high &&
           s->high<=0xffefffffUL && io->current()==s->vm;
}
int pal_win31_v86_alias(const PAL_Win31V86Io *io,const PAL_Win31V86Client *s,
                       unsigned long a,unsigned long mask,unsigned long *frame)
{
    unsigned long lo=0,hi=0;
    if(!frame || a>=0x100000UL || !(mask&1UL) || (mask&~V86_PTE_ACCESS) ||
       !current(io,s) || !pte(io,a,mask,&lo) || !pte(io,s->high+a,mask,&hi) ||
       (lo&V86_PTE_ACCESS)!=(hi&V86_PTE_ACCESS) ||
       (lo&V86_PTE_FRAME)!=(hi&V86_PTE_FRAME)) return 0;
    *frame=hi&V86_PTE_FRAME; return 1;
}
int pal_win31_v86_closed(const PAL_Win31V86Io *io,const PAL_Win31V86Client *s,
                        unsigned long page)
{
    unsigned long a,lo=0,hi=0;
    if(page<0xa0UL || page>0xffUL || !current(io,s)) return 0;
    a=page*4096UL;
    return pal_win31_v86_pte(io,a,&lo) && pal_win31_v86_pte(io,s->high+a,&hi) &&
           !(lo&V86_PTE_ACCESS) && !(hi&V86_PTE_ACCESS);
}
static int same(const RG_V86Frame *a,const RG_V86Frame *b)
{
    unsigned i;
    if(a->ip!=b->ip || a->flags!=b->flags) return 0;
    for(i=0;i<8u;++i) if(a->gpr[i]!=b->gpr[i]) return 0;
    for(i=0;i<6u;++i) if(a->seg[i]!=b->seg[i]) return 0;
    return 1;
}
int pal_win31_v86_matches(const PAL_Win31V86Io *io,PAL_Win31V86Client *s,
                 unsigned long page,const RG_V86Frame *expected)
{
    RG_V86Frame actual;
    return s && expected && pal_win31_v86_snapshot(io,s,s->vm,&actual) && same(&actual,expected) &&
           pal_win31_v86_closed(io,s,page);
}
static int checked(const PAL_Win31V86Io *io,PAL_Win31V86Client *s,
                   unsigned long page,const RG_V86Frame *expected,
                   PAL_Win31V86Check guard,void *guard_cookie)
{
    return (!guard || guard(guard_cookie)) &&
           pal_win31_v86_matches(io,s,page,expected) &&
           (!guard || guard(guard_cookie));
}

static PAL_Win31V86Completion complete(
    const PAL_Win31V86Io *io,PAL_Win31V86Client *s,unsigned long page,
    const RG_V86Frame *before,const RG_V86Byte *b,unsigned allow_restart_clear,
    PAL_Win31V86Event event,void *cookie,PAL_Win31V86Check guard,void *guard_cookie)
{
    RG_V86Frame after,partial;
    RG_V86Byte request;
    rg_u8 value;
    if(!s || !s->vm || !before || !b || !event || allow_restart_clear>1u ||
       page<0xa0UL || page>0xffUL || b->address/4096UL!=page ||
       b->writing>1u || b->reg>7u || b->length<2u || b->length>15u ||
       before->ip>0xffffUL-b->length || !(before->flags&0x20000UL) ||
       (before->flags&0x100UL) ||
       ((before->flags&0x10000UL) && !allow_restart_clear) ||
       !checked(io,s,page,before,guard,guard_cookie)) return PAL_V86_COMPLETE_REFUSED;
    after=*before; partial=*before; request=*b; value=request.value;
    if(!event(cookie,&request,&value)) return PAL_V86_COMPLETE_EVENT_FAILED;
    if(!checked(io,s,page,&after,guard,guard_cookie)) return PAL_V86_COMPLETE_STATE_LOST;
    after.flags &= ~0x10000UL;
    rg_v86_byte_retire(&after,&request,value);
    /* Keep IP last and, for guarded consumers, verify the exact
     * intermediate frame before any next native store. A dropped
     * result or flag store must not be followed by IP advancement. */
    if(!request.writing) {
        partial.gpr[request.reg&3u]=after.gpr[request.reg&3u];
        io->write32(s->frame+gpr_off[request.reg&3u],partial.gpr[request.reg&3u]);
        if(guard && !checked(io,s,page,&partial,guard,guard_cookie))
            return PAL_V86_COMPLETE_PUBLISH_FAILED;
    }
    if(partial.flags!=after.flags) {
        partial.flags=after.flags;
        io->write32(s->frame+0x2c,after.flags);
        if(guard && !checked(io,s,page,&partial,guard,guard_cookie))
            return PAL_V86_COMPLETE_PUBLISH_FAILED;
    }
    io->write32(s->frame+0x24,after.ip);
    if(!checked(io,s,page,&after,guard,guard_cookie)) return PAL_V86_COMPLETE_PUBLISH_FAILED;
    return PAL_V86_COMPLETE_RETIRED;
}
PAL_Win31V86Completion pal_win31_v86_complete(
    const PAL_Win31V86Io *io,PAL_Win31V86Client *s,unsigned long page,
    const RG_V86Frame *before,const RG_V86Byte *b,unsigned allow_restart_clear,
    PAL_Win31V86Event event,void *cookie)
{
    /* The tightly isolated PALRET consumer already proves its own
     * scope/sequence. Preserve its v0273 publication contract. */
    return complete(io,s,page,before,b,allow_restart_clear,event,cookie,0,0);
}
PAL_Win31V86Completion pal_win31_v86_complete_guarded(
    const PAL_Win31V86Io *io,PAL_Win31V86Client *s,unsigned long page,
    const RG_V86Frame *before,const RG_V86Byte *b,unsigned allow_restart_clear,
    PAL_Win31V86Event event,void *cookie,PAL_Win31V86Check guard,void *guard_cookie)
{
    if(!guard) return PAL_V86_COMPLETE_REFUSED;
    return complete(io,s,page,before,b,allow_restart_clear,event,cookie,guard,guard_cookie);
}
