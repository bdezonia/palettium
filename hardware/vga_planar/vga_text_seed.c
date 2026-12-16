/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_text_seed.h"
#include "vga_vm_storage_internal.h"
#include <limits.h>
#include <string.h>

#define TEXT_PAGE_BYTES 4096UL
#define TEXT_VISIBLE_BYTES 4000UL
#define TEXT_BYTES (8UL*TEXT_PAGE_BYTES)
#define GLYPH_STRIDE 32UL

static unsigned le16(const rg_u8 *p)
{
    return (unsigned)p[0]|((unsigned)p[1]<<8);
}
static int bios_shape(const PAL_VgaTextBios *b)
{
    return b && b->low[0]==3u && le16(b->low+1)==80u &&
           le16(b->low+3)==TEXT_PAGE_BYTES && !le16(b->low+5) &&
           !b->low[0x62u-0x49u] && le16(b->low+(0x63u-0x49u))==0x3d4u &&
           b->high[0]==24u && le16(b->high+1)==PAL_VGA_TEXT_HEIGHT;
}

/* Structural checks only, not firmware provenance or a complete
 * timing qualification. In particular the platform must qualify the
 * aligned odd/even memory/display organization over all text pages. */
static int text_shape(const PAL_VgaRegisterState *r)
{
    PAL_VgaTimingProfile timing;
    PAL_VgaCpuRoute c,a;
    if(!r || !r->valid || (r->misc&3u)!=3u || (r->seq[0]&3u)!=3u ||
       (r->seq[1]&32u) || (r->seq[2]&15u)!=3u || (r->seq[3]&63u) ||
       (r->seq[4]&14u)!=2u || (r->gc[1]&15u) || (r->gc[3]&31u) ||
       (r->gc[4]&3u) || (r->gc[5]&0x7bu)!=0x10u ||
       (r->gc[6]&15u)!=14u || r->gc[8]!=255u ||
       (r->attr[0x10]&1u) || !(r->attr_index&32u) ||
       (r->crtc[9]&0x9fu)!=15u || r->crtc[0x0c] || r->crtc[0x0d] ||
       r->crtc[0x13]!=40u ||
       !pal_vga_timing_vga_profile(r,&timing) ||
       timing.h_active!=80u || timing.v_active!=400u) return 0;
    /* Use the shared routing model, no host byte-layout casts. The
     * current initial text policy is confined to this qualified layout. */
    return pal_vga_memory_route(r,PAL_VGA_MEMORY_BYTES,0xb8000UL,
               PAL_VGA_LOCATION_ODD_ALIGNED,&c) &&
           pal_vga_memory_route(r,PAL_VGA_MEMORY_BYTES,0xb8001UL,
               PAL_VGA_LOCATION_ODD_ALIGNED,&a) &&
           c.byte.address==0 && c.byte.read_plane==0 &&
           a.byte.address==0 && a.byte.read_plane==1 &&
           (c.byte.write_planes&r->seq[2])==1u &&
           (a.byte.write_planes&r->seq[2])==2u &&
           pal_vga_route_write_ready(r,&c) && pal_vga_route_write_ready(r,&a);
}
int pal_vga_text_seed_capture(PAL_VgaTextSeed *t,const RG_VideoMap *map,
    const PAL_VgaVmStorage *s,RG_VideoVmRef ref,const PAL_VgaTextBios *bios,
    void *extra,PAL_VgaSeedExtra copy)
{
    const RG_VideoVmRegistry *r;
    unsigned g,k;
    rg_offset base;
    if(!t || t->valid || t->pending || !map || map->phase!=RG_MAP_BUSY || !s ||
       !pal_vga_storage_matches(s,ref) || !bios_shape(bios)) return 0;
    r=s->registry;
    if(map->registry!=r || r->system!=&s->entry || r->head!=&s->entry ||
       s->entry.next || ref.generation!=1UL || r->last_generation!=1UL ||
       r->owner->phase!=RG_VIDEO_SWITCHING || r->owner->current ||
       s->entry.state!=RG_VM_CREATING || s->slot.saved ||
       s->slot.snapshot_serial || s->guest.memory.slot ||
       s->image.binding!=s->binding || s->image.extra!=s->extra ||
       s->image.store!=&s->store || !pal_vga_storage_image_ready(&s->image) ||
       !text_shape(&s->image.regs) ||
       s->image.access.attr_data || s->image.access.dac_read ||
       s->image.access.dac_index || s->image.access.dac_component ||
       s->image.access.pending[0] || s->image.access.pending[1] ||
       (s->image.regs.crtc[0x0a]&0x3fu)!=(bios->low[0x61u-0x49u]&0x3fu) ||
       (s->image.regs.crtc[0x0b]&0x1fu)!=(bios->low[0x60u-0x49u]&0x1fu) ||
       (s->extra && (!extra || !copy || extra==s->extra)) ||
       (!s->extra && (extra || copy))) return 0;
    /* Only the approved active glyph scanlines from canonical plane 2.
     * Do not retain arbitrary padding or portions of the screen. */
    base=s->store.capacity/2UL;
    for(g=0;g<PAL_VGA_TEXT_GLYPHS;++g)
        if(!s->store.read(s->store.cookie,base+g*GLYPH_STRIDE,
                         t->glyph[g],PAL_VGA_TEXT_HEIGHT)) return 0;
    /* A fresh blank screen uses ASCII space, not a custom visible glyph. */
    for(k=0;k<PAL_VGA_TEXT_HEIGHT;++k)
        if(t->glyph[32][k]) return 0;
    if(copy && !copy(s->binding,extra,s->extra)) return 0;
    t->binding=s->binding; t->registry=r; t->map=map; t->system=ref;
    t->extra=extra; t->extra_copy=copy;
    t->regs=s->image.regs; t->access=s->image.access;
    t->regs.crtc[0x0e]=t->regs.crtc[0x0f]=0;
    t->bios=*bios;
    memset(t->bios.low+7,0,16u); /* eight BIOS cursor row/column pairs */
    t->pending=1;
    return 1;
}
int pal_vga_text_seed_accept(PAL_VgaTextSeed *t,const RG_VideoMap *map,RG_VideoMapResult result)
{
    const RG_VideoContext *s;
    if(!t || !t->pending || t->valid) return 0;
    t->pending=0;
    if(result!=RG_MAP_OK || !map || t->map!=map || t->registry!=map->registry ||
       !(s=rg_video_map_physical(map,t->system)) || s->snapshot_serial!=1UL)
        return 0;
    t->valid=1;
    return 1;
}
const PAL_VgaTextBios *pal_vga_text_seed_bios(const PAL_VgaTextSeed *t)
{
    return t && t->valid?&t->bios:NULL;
}
int pal_vga_text_seed_bios_matches(const PAL_VgaTextSeed *t,const PAL_VgaTextBios *bios)
{
    return t && t->valid && bios &&
           !memcmp(t->bios.low,bios->low,sizeof(bios->low)) &&
           !memcmp(t->bios.high,bios->high,sizeof(bios->high));
}

/* Deterministic image for the explicitly qualified canonical layout.
 * Odd/even byte locations in the accepted profile occupy aligned
 * rows, not the packed CPU offsets / 2. Clear every other byte of
 * every installed bank, including inactive font maps and padding. */
static rg_u8 initial_byte(const PAL_VgaTextSeed *t,unsigned p,rg_offset row)
{
    unsigned height;
    if(p<2u && row<TEXT_BYTES && !(row&1UL) &&
       row%TEXT_PAGE_BYTES<TEXT_VISIBLE_BYTES)
        return p==0?0x20u:0x07u;
    if(p==2u && row<GLYPH_STRIDE*PAL_VGA_TEXT_GLYPHS) {
        height=(unsigned)(row%GLYPH_STRIDE);
        if(height<PAL_VGA_TEXT_HEIGHT) return t->glyph[(unsigned)(row/GLYPH_STRIDE)][height];
    }
    return 0;
}
static int build(const PAL_VgaTextSeed *t,const RG_VideoStore *s,rg_u8 *buf,unsigned n)
{
    unsigned pass,p,k,chunk;
    rg_offset row,left,size=s->capacity/4UL;
    /* Verify after ALL writes, not each chunk: detects observable
     * aliasing and dropped/corrupt writes before publication. */
    for(pass=0;pass<2u;++pass)
        for(p=0;p<4u;++p)
            for(row=0;row<size;row+=chunk) {
                left=size-row; chunk=left<n?(unsigned)left:n;
                if(!pass) {
                    for(k=0;k<chunk;++k) buf[k]=initial_byte(t,p,row+k);
                    if(!s->write(s->cookie,p*size+row,buf,chunk)) return 0;
                } else {
                    if(!s->read(s->cookie,p*size+row,buf,chunk)) return 0;
                    for(k=0;k<chunk;++k)
                        if(buf[k]!=initial_byte(t,p,row+k)) return 0;
                }
            }
    return 1;
}
PAL_VgaVmStorageResult pal_vga_vm_storage_seed_text(PAL_VgaVmStorage *d,
    RG_VideoVmRef ref,const PAL_VgaTextSeed *t,const PAL_VgaTextBios *bios,
    rg_u8 *buf,unsigned n)
{
    const RG_VideoVm *system;
    if(!pal_vga_storage_seed_eligible(d,ref) || !t || !t->valid ||
       t->registry!=d->registry || t->binding!=d->binding ||
       !rg_video_map_ready(t->map) || t->map->registry!=d->registry ||
       !pal_vga_text_seed_bios_matches(t,bios) || !buf || !n ||
#if UINT_MAX > 65535UL
       n>65535u ||
#endif
       !(system=rg_video_vm_resolve(d->registry,t->system)) ||
       system!=d->registry->system || system==&d->entry ||
       system->state==RG_VM_CREATING || system->state==RG_VM_STOPPED ||
       (d->extra && (!t->extra || !t->extra_copy || d->extra==t->extra)) ||
       (!d->extra && (t->extra || t->extra_copy))) return PAL_VGA_VM_STORAGE_INVALID;
    d->image.regs.valid=0;
    d->image.latches.valid=0;
    pal_vga_access_invalidate(&d->image.access);
    if(!build(t,&d->store,buf,n) ||
       (t->extra_copy && !t->extra_copy(d->binding,d->extra,t->extra)))
        return PAL_VGA_VM_STORAGE_COPY_FAILED;
    d->image.regs=t->regs;
    d->image.access=t->access;
    /* Last row of canonical plane is generated zero in all four
     * planes. Choose defined zero latches at this private boundary. */
    d->image.scratch_address=d->store.capacity/4UL-1UL;
    memset(d->image.latches.bytes,0,4u);
    d->image.latches.valid=1;
    d->image.valid=1;
    return PAL_VGA_VM_STORAGE_OK;
}
