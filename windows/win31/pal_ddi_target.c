#include "pal_ddi_target.h"
#include "pal_planar_bitmap.h"
#include "rg_gdi_rop.h"
#include "rg_gdi_blit.h"

typedef struct TargetBinding {
    RG_Device memory;
    RG_Device *device;
    union {
        PAL_PlanarBitmap planar;
        PAL_BitmapAddress packed;
    } storage;
    const PAL_DDIMemory *io;
} TargetBinding;

static rg_u8 packed_read(void *ctx,rg_offset pos)
{
    TargetBinding *b=(TargetBinding *)ctx;
    PAL_U16 sel,off;
    if(!pal_ddi_bitmap_address(&b->storage.packed,pos,&sel,&off)) return 0;
    return b->io->read(b->io->cookie,sel,off);
}

static void packed_write(void *ctx,rg_offset pos,rg_u8 value)
{
    TargetBinding *b=(TargetBinding *)ctx;
    PAL_U16 sel,off;
    if(pal_ddi_bitmap_address(&b->storage.packed,pos,&sel,&off))
        b->io->write(b->io->cookie,sel,off,value);
}

static int resolve(PAL_DDISession *h,const PAL_DDIMemory *io,
                   const PAL_DDITarget *t,TargetBinding *b)
{
    RG_VramOps ops;
    RG_Device *screen;
    if(!h || !h->screen || !h->token || !pal_ddi_policy_valid(&h->policy) ||
       !t || !t->token) return 0;
    screen=h->screen(h->screen_context,h->token);
    if(!screen || screen->surface.format!=h->policy.format) return 0;
    if(!t->bitmap) {
        if(t->token!=h->token) return 0;
        b->device=screen;return 1;
    }
    if(t->token==h->token || !io || !io->read || !io->write) return 0;
    b->device=&b->memory;
    if(t->bitmap->bmPlanes==4) {
        if(h->policy.format!=RG_FMT_INDEX4) return 0;
        return pal_planar_ddb_bind(&b->storage.planar,b->device,t->bitmap,
                                  io->cookie,io->read,io->write);
    }
    if((t->bitmap->bmBitsPixel!=1 &&
        (h->policy.format!=RG_FMT_INDEX8 || t->bitmap->bmBitsPixel!=8)) ||
       !pal_ddi_bitmap_address_init(&b->storage.packed,t->bitmap)) return 0;
    b->io=io; ops.read_byte=packed_read; ops.write_byte=packed_write;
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

int pal_ddi_target_pixel(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *t,int x,int y,PAL_U32 color,unsigned rop2,
    PAL_U32 *result)
{
    TargetBinding binding;
    rg_pixel value;
    if(!result || !resolve(h,io,t,&binding) ||
       !rg_gdi_pixel(binding.device,x,y,(rg_pixel)color,rop2,&value))
        return 0;
    *result=(PAL_U32)value; return 1;
}

int pal_ddi_target_scanlr(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *t,int x,int y,PAL_U32 color,unsigned style,int *found)
{
    TargetBinding binding;
    return resolve(h,io,t,&binding) &&
        rg_gdi_scanlr(binding.device,x,y,(rg_pixel)color,style,found);
}

static int target_blit(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *dst,int dx,int dy,
    const PAL_DDITarget *src,int sx,int sy,int w,int height,
    unsigned long rop,const PAL_U32 *pattern,const PAL_DDIMaskColors *colors,
    const RG_Brush *brush,const PAL_DDIDrawMode *mode,int objects)
{
    TargetBinding db,sb;
    RG_Device *d,*s=0;
    rg_pixel p=0,text=0,bg=0;
    RG_Brush resolved;
    int tiled=0;
    PAL_DDIMaskColors mc;
    unsigned code=rg_gdi_rop3_code(rop);
    int uses_pattern=rg_gdi_rop3_to_rop2(code)<0;
    int uses_source=(code&0x33u)!=((code>>2)&0x33u);
    if(w<=0 || height<=0 || !resolve(h,io,dst,&db)) return 0;
    d=db.device;
    if(uses_pattern) {
        if(objects) {
            if(!pal_ddi_brush_resolve(&h->policy,d->surface.format,
                                         brush,mode,&resolved)) return 0;
            if(resolved.style==RG_BRUSH_PATTERN) tiled=1;
            else if(resolved.style==RG_BRUSH_SOLID) p=resolved.foreground;
            else return 0;
        } else {
            if(!pattern || *pattern>d->surface.pixel_ops->mask) return 0;
            p=(rg_pixel)*pattern;
        }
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
            rg_pixel limit=rg_pixel_ops_for_format(h->policy.format)->mask;
            if(objects) {
                if(!mode || !pal_ddi_draw_layout_ok()) return 0;
                mc.text=mode->text; mc.background=mode->background;
                colors=&mc;
            }
            if(!colors || colors->background>limit ||
               (d->surface.format!=RG_FMT_INDEX1 && colors->text>limit))
                return 0;
            if(d->surface.format!=RG_FMT_INDEX1) text=(rg_pixel)colors->text;
            bg=(rg_pixel)colors->background;
        }
    }
    if(tiled)
        return rg_gdi_blit_tile(d,s,dx,dy,sx,sy,w,height,rop,&resolved,text,bg);
    return rg_gdi_blit_pattern(d,s,dx,dy,sx,sy,w,height,rop,p,text,bg);
}

int pal_ddi_target_blit(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *dst,int dx,int dy,
    const PAL_DDITarget *src,int sx,int sy,int w,int height,
    unsigned long rop,const PAL_U32 *pattern,const PAL_DDIMaskColors *colors)
{
    return target_blit(h,io,dst,dx,dy,src,sx,sy,w,height,rop,pattern,
                       colors,0,0,0);
}

int pal_ddi_target_object_blit(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *dst,int dx,int dy,
    const PAL_DDITarget *src,int sx,int sy,int w,int height,
    unsigned long rop,const RG_Brush *brush,const PAL_DDIDrawMode *mode)
{
    return target_blit(h,io,dst,dx,dy,src,sx,sy,w,height,rop,0,0,brush,mode,1);
}

int pal_ddi_target_tile(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *src,unsigned ox,unsigned oy,RG_Brush *out)
{
    TargetBinding b;
    rg_pixel tile[64];
    unsigned x,y;
    if(!out || !src || !src->bitmap ||
       src->bitmap->bmWidth!=8 || src->bitmap->bmHeight!=8 ||
       !resolve(h,io,src,&b)) return 0;
    for(y=0;y<8u;++y) for(x=0;x<8u;++x)
        if(!rg_get_pixel(b.device,x,y,&tile[8u*y+x])) return 0;
    return rg_brush_realize_pattern_physical(b.device->surface.format,
                     tile,(8u-ox)&7u,(8u-oy)&7u,out);
}

int pal_ddi_target_output(PAL_DDISession *h,const PAL_DDIMemory *io,
    const PAL_DDITarget *dst,unsigned style,unsigned n,const PAL_POINT16 *pt,
    const PAL_Rect16 *clip,const RG_Pen *pen,const RG_Brush *brush,
    const PAL_DDIDrawMode *mode)
{
    TargetBinding b;
    RG_Pen p;
    RG_Brush br;
    RG_Rect c,r;
    const RG_Rect *cp=0;
    unsigned i;
    if(!pt || n<2u || n>16384u ||
       (style!=4u && style!=6u && style!=18u) ||
       (style==6u && n!=2u) || !pal_ddi_draw_geometry(mode) ||
       !resolve(h,io,dst,&b)) return 0;
    if(clip) {
        c.left=clip->left; c.top=clip->top;
        c.right=clip->right; c.bottom=clip->bottom;
        if(c.left>c.right || c.top>c.bottom) return 0;
        cp=&c;
    }
    if(pen && !pal_ddi_pen_resolve(&h->policy,b.device->surface.format,
                                      pen,&p)) return 0;
    if(style!=18u && brush &&
       !pal_ddi_brush_resolve(&h->policy,b.device->surface.format,
                                 brush,mode,&br)) return 0;
    if(style==4u) {
        for(i=1;i<n;++i) if(pt[i].x>pt[i].y) return 0;
        for(i=1;i<n;++i)
            if(!rg_gdi_output_scanline(b.device,pt[0].y,pt[i].x,pt[i].y,cp,
                 pen?&p:0,brush?&br:0,mode->rop2,mode->background_mode)) return 0;
        return 1;
    }
    if(style==18u) {
        for(i=1;i<n;++i)
            if(!rg_gdi_output_segment(b.device,pt[i-1].x,pt[i-1].y,
                 pt[i].x,pt[i].y,cp,pen?&p:0,mode->rop2)) return 0;
        return 1;
    }
    r.left=pt[0].x; r.top=pt[0].y; r.right=pt[1].x; r.bottom=pt[1].y;
    return rg_gdi_output_rectangle(b.device,r,cp,pen?&p:0,brush?&br:0,
                                   mode->rop2,mode->background_mode);
}
