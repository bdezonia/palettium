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

static int text_ready(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    PAL_VgaVmStorage *v=&g->storage;
    const PAL_VgaTextSeed *seed=s->config.seed;
    const PAL_VgaRegisterState *r=&v->image.regs;
    const RG_VideoStore *store=&v->store;
    if(!seed->valid || seed->binding!=v->binding || v->image.binding!=v->binding ||
       v->image.store!=store || v->guest.memory.image!=&v->image ||
       rg_video_map_guest(&s->runtime->map,v->entry.ref)!=&v->slot ||
       pal_vga_guest_memory_check(&v->guest.memory)!=PAL_VGA_GUEST_OK ||
       !same_layout(r,&seed->regs)) return 0;
    if(v->guest.ops) {
        if(!v->guest.ops->text_layout_matches ||
           !v->guest.ops->text_layout_matches(v->image.extra,seed->extra)) return 0;
    } else if(v->image.extra || seed->extra) return 0;

    return 1;
}

static PAL_VgaVmStorage *page_guest(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_VddGuestRecord *g=pal_win31_vdd_session_find(s,ref);
    if(!g || s->closing || !s->runtime->config.private_lab ||
       !g->initialized || g->terminating || g->presentation!=PAL_VDD_WINDOWED ||
       g->storage.entry.state!=RG_VM_RUNNABLE ||
       pal_win31_vdd_session_lookup(s,ref)!=&g->binding || !text_ready(s,g)) return 0;
    return &g->storage;
}

/* Transfer just the even rows of planes 0 and 1. In compare mode
 * check the entire prior image before permitting a single write. */
static int page_matches(const RG_VideoStore *store,const rg_u8 *expected,rg_u8 *out)
{
    unsigned p,i,j;
    rg_u8 block[128];
    for(p=0;p<2;++p)
        for(i=0;i<4096u;i+=sizeof(block)) {
            if(!store->read(store->cookie,p*(store->capacity/4UL)+i,block,sizeof(block)))
                return 0;
            for(j=0;j<sizeof(block);j+=2) {
                if(expected && expected[i+j+p]!=block[j]) return 0;
                if(out) out[i+j+p]=block[j];
            }
        }
    return 1;
}
int pal_win31_vdd_text_export(PAL_VddSession *s,RG_VideoVmRef ref,
                              PAL_VddTextBaseline *base,rg_u8 *ram)
{
    PAL_VgaVmStorage *v;
    if(!base || !ram || base->ref.handle || base->ref.generation ||
       !(v=page_guest(s,ref)) || !page_matches(&v->store,0,base->bytes)) return 0;
    memcpy(ram,base->bytes,sizeof(base->bytes));
    base->ref=ref;
    return 1;
}
int pal_win31_vdd_text_commit(PAL_VddSession *s,RG_VideoVmRef ref,
                              PAL_VddTextBaseline *base,const rg_u8 *ram)
{
    PAL_VgaVmStorage *v;
    unsigned i;
    if(!base || !ram || base->ref.handle!=ref.handle ||
       base->ref.generation!=ref.generation || !(v=page_guest(s,ref)) ||
       !page_matches(&v->store,base->bytes,0)) return 0;
    if(!memcmp(ram,base->bytes,sizeof(base->bytes))) return 1;
    /* Use the board's actual byte route. Batch the modification notice
     * until the complete page has been verified. Never retry partial I/O. */
    for(i=0;i<sizeof(base->bytes);++i)
        if(ram[i]!=base->bytes[i] &&
           pal_vga_guest_memory_write(&v->guest.memory,0xb8000UL+i,ram[i])!=PAL_VGA_GUEST_OK)
            goto failed;
    if(!page_matches(&v->store,ram,0)) goto failed;
    memcpy(base->bytes,ram,sizeof(base->bytes));
    if(v->guest.written) v->guest.written(v->guest.written_cookie);
    return 1;
failed:
    (void)pal_vga_guest_memory_fault(&v->guest.memory);
    return 0;
}

int pal_win31_vdd_capture_text(PAL_VddSession *s,PAL_VddGuestRecord *g,PAL_VddTextFrame *f)
{
    PAL_VgaVmStorage *v=&g->storage;
    const PAL_VgaRegisterState *r=&v->image.regs;
    const RG_VideoStore *store=&v->store;
    rg_offset plane=store->capacity/4UL;
    rg_u8 bytes[80];
    unsigned p,i,j;
    PAL_TextLease *l=s->config.text_page;
    if(!text_ready(s,g) || (l && (l->failed || l->busy))) return 0;
    if(l && l->open) {
        /* Freeze the guest's visible bytes once. The planes are stale
         * while mapped, and shell acknowledgement can arrive later. */
        if(!l->linked || !l->ram || !l->handle ||
           l->ref.handle!=v->entry.ref.handle ||
           l->ref.generation!=v->entry.ref.generation ||
           l->base.ref.handle!=l->ref.handle ||
           l->base.ref.generation!=l->ref.generation) return 0;
        memcpy(f->cells,l->ram,sizeof(f->cells));
    } else {
        /* Unmapped text uses alternating character and attribute planes. */
        for(p=0;p<2;++p)
            for(i=0;i<sizeof(f->cells);i+=sizeof(bytes)) {
                if(!store->read(store->cookie,p*plane+i,bytes,sizeof(bytes))) return 0;
                for(j=0;j<sizeof(bytes);j+=2) f->cells[i+j+p]=bytes[j];
            }
    }
    for(i=0;i<256;++i)
        if(!store->read(store->cookie,2*plane+i*32UL,f->glyph[i],16)) return 0;
    memcpy(f->dac,r->dac,sizeof(f->dac));
    memcpy(f->palette,r->attr,sizeof(f->palette));
    f->mode=r->attr[16];
    f->planes=r->attr[18];
    f->select_color=r->attr[20];
    f->pel_mask=r->pel_mask;
    f->hidden=g->hidden!=0;
    f->cursor[0]=r->crtc[10]; f->cursor[1]=r->crtc[11];
    f->cursor[2]=r->crtc[14]; f->cursor[3]=r->crtc[15];
    return 1;
}
