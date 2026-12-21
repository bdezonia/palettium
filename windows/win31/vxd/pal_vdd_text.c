/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"
#include <string.h>

/* Only interpret the organization qualified at firmware capture. Cursor
 * registers and palette entries can vary independently of the layout.
 * CRTC 0a/0b and 0e/0f are captured separately below. */
static int same_layout(const PAL_VgaRegisterState *r,const PAL_VgaRegisterState *seed)
{
    return r->misc==seed->misc && (r->attr_index&32u) &&
           !memcmp(r->seq,seed->seq,sizeof(r->seq)) &&
           !memcmp(r->gc,seed->gc,sizeof(r->gc)) &&
           !memcmp(r->attr+16,seed->attr+16,5) &&
           !memcmp(r->crtc,seed->crtc,10) &&
           !memcmp(r->crtc+12,seed->crtc+12,2) &&
           !memcmp(r->crtc+16,seed->crtc+16,9);
}

int pal_win31_vdd_capture_text(PAL_VddSession *s,PAL_VddGuestRecord *g,PAL_VddTextFrame *f)
{
    PAL_VgaVmStorage *v=&g->storage;
    const PAL_VgaTextSeed *seed=s->config.seed;
    const PAL_VgaRegisterState *r=&v->image.regs;
    const RG_VideoStore *store=&v->store;
    rg_offset plane=store->capacity/4UL;
    rg_u8 bytes[80];
    unsigned p,i,j;
    if(!seed->valid || seed->binding!=v->binding || v->image.binding!=v->binding ||
       v->image.store!=store || v->guest.memory.image!=&v->image ||
       rg_video_map_guest(&s->runtime->map,v->entry.ref)!=&v->slot ||
       pal_vga_guest_memory_check(&v->guest.memory)!=PAL_VGA_GUEST_OK ||
       !same_layout(r,&seed->regs)) return 0;
    if(v->guest.ops) {
        if(!v->guest.ops->text_layout_matches ||
           !v->guest.ops->text_layout_matches(v->image.extra,seed->extra)) return 0;
    } else if(v->image.extra || seed->extra) return 0;

    /* The qualified odd/even layout places both planes' visible bytes
     * at even offsets. Direct backing reads leave VGA latches untouched. */
    for(p=0;p<2;++p)
        for(i=0;i<sizeof(f->cells);i+=sizeof(bytes)) {
            if(!store->read(store->cookie,p*plane+i,bytes,sizeof(bytes))) return 0;
            for(j=0;j<sizeof(bytes);j+=2) f->cells[i+j+p]=bytes[j];
        }
    for(i=0;i<256;++i)
        if(!store->read(store->cookie,2*plane+i*32UL,f->glyph[i],16)) return 0;
    memcpy(f->dac,r->dac,sizeof(f->dac));
    memcpy(f->palette,r->attr,sizeof(f->palette));
    f->pel_mask=r->pel_mask;
    f->hidden=g->hidden!=0;
    f->cursor[0]=r->crtc[10]; f->cursor[1]=r->crtc[11];
    f->cursor[2]=r->crtc[14]; f->cursor[3]=r->crtc[15];
    return 1;
}
