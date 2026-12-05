#include "pal_planar_target.h"
#include "pal_bitmap_device.h"
#include "rg_gdi_rop.h"
#include "rg_gdi_blit.h"

typedef struct TargetBinding {
    RG_Device memory;
    RG_Device *device;
    PAL_PlanarBitmap planar;
    PAL_BitmapAddress mono;
    const PAL_PlanarMemory *io;
} TargetBinding;

static rg_u8 mono_read(void *ctx,rg_offset pos)
{
    TargetBinding *b=(TargetBinding *)ctx;
    PAL_U16 sel,off;
    if(!pal_ddi_bitmap_address(&b->mono,pos,&sel,&off)) return 0;
    return b->io->read(b->io->cookie,sel,off);
}

static void mono_write(void *ctx,rg_offset pos,rg_u8 value)
{
    TargetBinding *b=(TargetBinding *)ctx;
    PAL_U16 sel,off;
    if(pal_ddi_bitmap_address(&b->mono,pos,&sel,&off))
        b->io->write(b->io->cookie,sel,off,value);
}

static int resolve(PAL_PlanarScreen *h,const PAL_PlanarMemory *io,
                   const PAL_PlanarTarget *t,TargetBinding *b)
{
    RG_VramOps ops;
    if(!h || !pal_planar_screen_device(h,h->token) || !t || !t->token)
        return 0;
    if(!t->bitmap) {
        b->device=pal_planar_screen_device(h,t->token);
        return b->device!=0;
    }
    if(t->token==h->token || !io || !io->read || !io->write) return 0;
    b->device=&b->memory;
    if(t->bitmap->bmPlanes==4)
        return pal_planar_ddb_bind(&b->planar,b->device,t->bitmap,
                                  io->cookie,io->read,io->write);
    if(t->bitmap->bmBitsPixel!=1 ||
       !pal_ddi_bitmap_address_init(&b->mono,t->bitmap)) return 0;
    b->io=io; ops.read_byte=mono_read; ops.write_byte=mono_write;
    return pal_ddi_bitmap_device(b->device,t->bitmap,ops,b);
}

/* Compare only storage-relevant validated fields, not reserved metadata.
 * Small-layout ignored huge fields do not distinguish identical views. */
static int same_view(const PAL_BITMAP16 *a,const PAL_BITMAP16 *b)
{
    return a->bmBits==b->bmBits && a->bmWidth==b->bmWidth &&
           a->bmHeight==b->bmHeight && a->bmWidthBytes==b->bmWidthBytes &&
           a->bmPlanes==b->bmPlanes && a->bmBitsPixel==b->bmBitsPixel &&
           a->bmSegmentIndex==b->bmSegmentIndex &&
           (!a->bmSegmentIndex || a->bmScanSegment==b->bmScanSegment);
}

static unsigned long last_selector(const PAL_BITMAP16 *b)
{
    unsigned long sel=b->bmBits>>16;
    if(b->bmSegmentIndex)
        sel+=((unsigned long)(unsigned)b->bmHeight-1UL)/
            (PAL_U16)b->bmScanSegment*(PAL_U16)b->bmSegmentIndex;
    return sel;
}

/* Refuse conflicting views before any I/O. For huge bitmaps the
 * selector range is conservative (may include unused selectors).
 * Distinct small spans within one selector are safe when disjoint. */
static int possible_overlap(const PAL_BITMAP16 *a,const PAL_BITMAP16 *b)
{
    unsigned long as=a->bmBits>>16,bs=b->bmBits>>16,ao,bo;
    if(last_selector(a)<bs || last_selector(b)<as) return 0;
    if(a->bmSegmentIndex || b->bmSegmentIndex) return 1;
    ao=a->bmBits&65535UL; bo=b->bmBits&65535UL;
    return ao<bo+(unsigned long)b->bmWidthPlanes*b->bmPlanes &&
           bo<ao+(unsigned long)a->bmWidthPlanes*a->bmPlanes;
}

int pal_planar_target_pixel(PAL_PlanarScreen *h,const PAL_PlanarMemory *io,
    const PAL_PlanarTarget *t,int x,int y,PAL_U32 color,unsigned rop2,
    PAL_U32 *result)
{
    TargetBinding binding;
    rg_pixel value;
    if(!result || !resolve(h,io,t,&binding) ||
       !rg_gdi_pixel(binding.device,x,y,(rg_pixel)color,rop2,&value))
        return 0;
    *result=(PAL_U32)value; return 1;
}

int pal_planar_target_scanlr(PAL_PlanarScreen *h,const PAL_PlanarMemory *io,
    const PAL_PlanarTarget *t,int x,int y,PAL_U32 color,unsigned style,int *found)
{
    TargetBinding binding;
    return resolve(h,io,t,&binding) &&
        rg_gdi_scanlr(binding.device,x,y,(rg_pixel)color,style,found);
}

int pal_planar_target_blit(PAL_PlanarScreen *h,const PAL_PlanarMemory *io,
    const PAL_PlanarTarget *dst,int dx,int dy,
    const PAL_PlanarTarget *src,int sx,int sy,int w,int height,
    unsigned long rop,const PAL_U32 *pattern,const PAL_PlanarMaskColors *colors)
{
    TargetBinding db,sb;
    RG_Device *d,*s=0;
    rg_pixel p=0,text=0,bg=0;
    unsigned code=rg_gdi_rop3_code(rop);
    int uses_pattern=rg_gdi_rop3_to_rop2(code)<0;
    int uses_source=(code&0x33u)!=((code>>2)&0x33u);
    if(w<=0 || height<=0 || !resolve(h,io,dst,&db)) return 0;
    d=db.device;
    if(uses_pattern) {
        if(!pattern || *pattern>d->surface.pixel_ops->mask) return 0;
        p=(rg_pixel)*pattern;
    }
    if(uses_source) {
        if(!resolve(h,io,src,&sb)) return 0;
        s=sb.device;
        if(dst->bitmap && src->bitmap) {
            if(same_view(dst->bitmap,src->bitmap)) s=d;
            else if(dst->token==src->token ||
                    possible_overlap(dst->bitmap,src->bitmap)) return 0;
        }
        if(d->surface.format!=s->surface.format) {
            if(!colors || colors->background>15UL ||
               (d->surface.format==RG_FMT_INDEX4 && colors->text>15UL))
                return 0;
            if(d->surface.format==RG_FMT_INDEX4) text=(rg_pixel)colors->text;
            bg=(rg_pixel)colors->background;
        }
    }
    return rg_gdi_blit_pattern(d,s,dx,dy,sx,sy,w,height,rop,p,text,bg);
}
