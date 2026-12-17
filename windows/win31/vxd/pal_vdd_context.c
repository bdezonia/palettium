/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_context.h"

int pal_win31_vdd_context_bind(PAL_Win31VddContext *c,PAL_Win31VddBus *b,
    const PAL_Win31VddFence *f,const PAL_VgaContextIo *binding,rg_u8 *buf,unsigned n)
{
    if(!c || c->bus || !b || b->phase!=PAL_VDD_BUS_IDLE || !f ||
       f->control!=b->control || !binding || binding->io!=&b->io ||
       !buf || n<2u || n>65535UL) return 0;
    c->bus=b; c->fence=f; c->binding=binding; c->buffer=buf; c->size=n;
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    return 1;
}
static int begin(PAL_Win31VddContext *c,const PAL_VgaContextImage *i)
{
    return c && c->bus && i && i->binding==c->binding &&
           c->fence->registry && c->fence->registry->owner &&
           c->fence->registry->owner->phase==RG_VIDEO_SWITCHING &&
           pal_win31_vdd_bus_begin(c->bus,c->fence);
}
static int end(PAL_Win31VddContext *c,int ok)
{
    if(pal_win31_vdd_bus_end(c->bus,ok)) return 1;
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    return 0;
}
static int quiet(void *cookie,void *storage)
{
    PAL_Win31VddContext *c=cookie;
    return begin(c,storage) && end(c,1);
}
static int capture(void *cookie,void *storage)
{
    PAL_Win31VddContext *c=cookie;
    PAL_VgaContextImage *i=storage;
    int ok;
    if(!begin(c,i)) return 0;
    ok=pal_vga_context_capture(c->binding,i,&c->access,&c->scratch,c->buffer,c->size);
    /* Capture leaves hardware blank and phases normalized. The next
     * restore must establish fresh physical access/scratch evidence. */
    pal_vga_access_invalidate(&c->access);
    pal_vga_scratch_forget(&c->scratch);
    return end(c,ok);
}
static int restore(void *cookie,const void *storage)
{
    PAL_Win31VddContext *c=cookie;
    const PAL_VgaContextImage *i=storage;
    int ok;
    if(!begin(c,i)) return 0;
    ok=pal_vga_context_restore(c->binding,i,&c->verification,&c->scratch,c->buffer,c->size);
    if(!end(c,ok)) return 0;
    c->access=i->access;
    return 1;
}
const RG_VideoOps pal_win31_vdd_context_ops={quiet,capture,restore,0};
int pal_win31_vdd_context_initial(PAL_Win31VddContext *c,PAL_VgaContextImage *i,rg_offset row)
{
    int ok;
    if(!c || !c->fence || c->fence->control->stage!=PAL_VDD_START_SYSTEM_INIT ||
       !begin(c,i)) return 0;
    ok=pal_vga_context_capture_initial(c->binding,i,row,c->buffer,c->size);
    return end(c,ok);
}
