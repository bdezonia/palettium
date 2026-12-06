#include "rg_gdi_blit.h"
#include "rg_gdi_rop.h"
static int blit_pixels(RG_Device *, RG_Device *, int,int,int,int,int,int,
                       unsigned long,const RG_Brush *,rg_pixel,rg_pixel,
                       rg_pixel,RG_SourceTranslateFn,const void *);

int rg_gdi_blit_rop3(RG_Device *dst, RG_Device *src,
                     int dx, int dy, int sx, int sy,
                     int width, int height, unsigned long win_rop)
{
    int rop2;
    if (!dst || !src || width <= 0 || height <= 0) return 0;
    if (!dst->surface.width || !dst->surface.height ||
        !src->surface.width || !src->surface.height ||
        dst->surface.stride < rg_min_stride(dst->surface.format, dst->surface.width) ||
        src->surface.stride < rg_min_stride(src->surface.format, src->surface.width) ||
        dst->surface.format != src->surface.format) return 0;
    if ((!dst->surface.pixels && (!dst->vram.read_byte || !dst->vram.write_byte)) ||
        (!src->surface.pixels && (!src->vram.read_byte || !src->vram.write_byte)))
        return 0;
    rop2 = rg_gdi_rop3_to_rop2(rg_gdi_rop3_code(win_rop));
    if (rop2 < 0) return 0;
    /* Preserve card-specific hardware overrides when present. */
    if (!dst->ops.blit) return 0;
    if(dst->ops.blit==rg_software_blit && dst->read_plane && src->read_plane &&
       dst->ops.pixel==rg_software_pixel && src->ops.pixel==rg_software_pixel &&
       (rop2&3)!=((rop2>>2)&3))
        return blit_pixels(dst,src,dx,dy,sx,sy,width,height,win_rop,0,0,0,0,0,0);
    dst->ops.blit(dst, src, dx, dy, sx, sy, width, height, (unsigned)rop2);
    return 1;
}

unsigned rg_gdi_mono_color(rg_pixel physical, rg_pixel background_color)
{
    return physical == background_color ? 1u : 0u;
}

/* Raw and Windows mono-mask transfers have different semantics from RGB
 * translation. Validate colors once, against the surface whose physical
 * representation they use. Retain the legacy byte argument checks for
 * raw 1/8-bit transfers and the unused text color on INDEX8 -> mono. */
static int mask_colors_valid(const RG_Device *dst, const RG_Device *src,
                             rg_pixel text, rg_pixel background)
{
    RG_PixelFormat df=dst->surface.format, sf=src->surface.format;
    if (df==sf)
        return (df!=RG_FMT_INDEX1 && df!=RG_FMT_INDEX8) ||
               (text<=255UL && background<=255UL);
    if (sf==RG_FMT_INDEX1)
        return text<=dst->surface.pixel_ops->mask &&
               background<=dst->surface.pixel_ops->mask;
    if (df==RG_FMT_INDEX1)
        return background<=src->surface.pixel_ops->mask &&
               (sf!=RG_FMT_INDEX8 || text<=255UL);
    return 0; /* use explicit color models for other mixed formats */
}

static rg_pixel mask_source_pixel(RG_PixelFormat df, RG_PixelFormat sf,
                                  rg_pixel from, rg_pixel text,
                                  rg_pixel background)
{
    if (sf==df) return from;
    if (sf==RG_FMT_INDEX1) return from?background:text;
    return rg_gdi_mono_color(from,background);
}

/* Both operands have been jointly clipped and validated. Optimize only
 * the default pixel writer, so custom hardware pixel hooks keep their
 * established call semantics. Mask destinations are accumulated a byte
 * at a time; mask sources are decoded once per eight pixels. */
static void mask_rows(RG_Device *dst, RG_Device *src,
                      unsigned dx,unsigned dy,unsigned sx,unsigned sy,
                      unsigned w,unsigned h,unsigned truth,
                      rg_pixel text,rg_pixel background)
{
    const RG_PixelOps *dp=dst->surface.pixel_ops,*sp=src->surface.pixel_ops;
    rg_offset dr=(rg_offset)dy*dst->surface.stride;
    rg_offset sr=(rg_offset)sy*src->surface.stride;
    rg_pixel lo[2],hi[2],v,c;
    unsigned x,end,at,bit,byte,which;
    int mono_dest=dst->surface.format==RG_FMT_INDEX1;
    if(!mono_dest) {
        lo[0]=rg_gdi_rop2_pixel(truth+1u,text,0,dp->mask);
        hi[0]=rg_gdi_rop2_pixel(truth+1u,text,dp->mask,dp->mask);
        lo[1]=rg_gdi_rop2_pixel(truth+1u,background,0,dp->mask);
        hi[1]=rg_gdi_rop2_pixel(truth+1u,background,dp->mask,dp->mask);
    }
    while(h--) {
        x=0;
        while(x<w) {
            at=(mono_dest?dx:sx)+x;
            bit=0x80u>>(at&7u);
            end=x+8u-(at&7u);
            if(end>w) end=w;
            if(mono_dest) {
                byte=rg_read_byte(dst,dr+at/8u);
                for(;x<end;++x,bit>>=1) {
                    which=sp->get(src,sr,sx+x)==background?2u:0u;
                    if(byte&bit) ++which;
                    if(truth&(1u<<which)) byte|=bit;
                    else byte&=~bit;
                }
                rg_write_byte(dst,dr+at/8u,(rg_u8)byte);
            } else {
                byte=rg_read_byte(src,sr+at/8u);
                for(;x<end;++x,bit>>=1) {
                    which=(byte&bit)?1u:0u;
                    c=lo[which]; v=hi[which];
                    if(c==0 && v==dp->mask) continue;
                    if(c!=v) {
                        rg_pixel old=dp->get(dst,dr,dx+x);
                        c=(old&v)|(~old&c);
                    }
                    dp->put(dst,dr,dx+x,c);
                }
            }
        }
        dr+=dst->surface.stride; sr+=src->surface.stride;
    }
}

/* Preserve same-format hardware acceleration; cross-format conversions
 * use the shared surface pixel operations and hardware pixel overrides.
 * Coordinates are clipped jointly so invalid extent never reads/writes
 * outside either bitmap. No allocation or separate rendering engine. */
int rg_gdi_blit_color(RG_Device *dst, RG_Device *src,
                      int dx, int dy, int sx, int sy,
                      int width, int height, unsigned long win_rop,
                      rg_pixel text_color, rg_pixel background_color)
{
    int truth;
    long l=0, t=0, r=width, b=height, q, x, y;
    rg_pixel from, old;
    rg_pixel converted;
    RG_PixelFormat df, sf;
    if (!dst || !src || width <= 0 || height <= 0 ||
        !dst->ops.pixel || !dst->ops.blit ||
        !dst->surface.width || !dst->surface.height ||
        !src->surface.width || !src->surface.height ||
        (!dst->surface.pixels && (!dst->vram.read_byte || !dst->vram.write_byte)) ||
        (!src->surface.pixels && (!src->vram.read_byte || !src->vram.write_byte)) ||
        !dst->surface.pixel_ops || !src->surface.pixel_ops) return 0;
    truth = rg_gdi_rop3_to_rop2(rg_gdi_rop3_code(win_rop));
    if (truth < 0) return 0;
    df=dst->surface.format; sf=src->surface.format;
    if (!mask_colors_valid(dst,src,text_color,background_color)) return 0;
    if (df == sf) return rg_gdi_blit_rop3(dst, src, dx, dy, sx, sy,
                                           width, height, win_rop);
    q=-(long)dx; if (l<q) l=q;
    q=-(long)sx; if (l<q) l=q;
    q=(long)dst->surface.width-(long)dx; if (r>q) r=q;
    q=(long)src->surface.width-(long)sx; if (r>q) r=q;
    q=-(long)dy; if (t<q) t=q;
    q=-(long)sy; if (t<q) t=q;
    q=(long)dst->surface.height-(long)dy; if (b>q) b=q;
    q=(long)src->surface.height-(long)sy; if (b>q) b=q;
    if (l>=r || t>=b) return 1;
    if (dst->ops.pixel==rg_software_pixel) {
        if (!rg_pixel_valid(dst,(int)(dx+l),(int)(dy+t)) ||
            !rg_pixel_valid(src,(int)(sx+l),(int)(sy+t))) return 0;
        if(rg_gdi_plane_blit(dst,src,(unsigned)(dx+l),(unsigned)(dy+t),
                      (unsigned)(sx+l),(unsigned)(sy+t),(unsigned)(r-l),
                      (unsigned)(b-t),rg_gdi_rop3_code(win_rop),0,0,
                      text_color,background_color)) return 1;
        mask_rows(dst,src,(unsigned)(dx+l),(unsigned)(dy+t),
                  (unsigned)(sx+l),(unsigned)(sy+t),
                  (unsigned)(r-l),(unsigned)(b-t),(unsigned)truth,
                  text_color,background_color);
        return 1;
    }
    for (y=t; y<b; ++y) for (x=l; x<r; ++x) {
        if (!rg_get_pixel(src, sx+(int)x, sy+(int)y, &from)) return 0;
        converted=mask_source_pixel(df,sf,from,text_color,background_color);
        if (truth == (int)RG_ROP_COPY) old=converted;
        else {
            if (!rg_get_pixel(dst, dx+(int)x, dy+(int)y, &old)) return 0;
            old=rg_gdi_rop2_pixel((unsigned)truth+1u,converted,old,
                                  dst->surface.pixel_ops->mask);
        }
        dst->ops.pixel(dst, dx+(int)x, dy+(int)y,old);
    }
    return 1;
}

/* Source-independent ROP3, using a solid pattern when needed.  Preserve
 * fill overrides for destination-independent operations.  All geometry is
 * clipped before access; the caller owns cursor exclusion. */
int rg_gdi_blit_solid(RG_Device *dst, int dx, int dy, int width, int height,
                       unsigned long win_rop, rg_pixel pattern)
{
    unsigned code=rg_gdi_rop3_code(win_rop);
    rg_pixel mask, lo, hi;
    long l=dx, t=dy, r=l+(long)width, b=t+(long)height, x,y;
    rg_pixel old;
    if (!dst || width<=0 || height<=0 || !dst->ops.fill || !dst->ops.pixel ||
        !dst->surface.width || !dst->surface.height ||
        (!dst->surface.pixels && (!dst->vram.read_byte || !dst->vram.write_byte)) ||
        (code & 0x33u)!=((code>>2)&0x33u)) return 0;
    if (!dst->surface.pixel_ops) return 0;
    mask=dst->surface.pixel_ops->mask;
    if (pattern>mask) return 0;
    lo=rg_gdi_rop3_pixel(code,pattern,0,0,mask);
    hi=rg_gdi_rop3_pixel(code,pattern,0,mask,mask);
    if (lo==hi) {
        dst->ops.fill(dst,dx,dy,width,height,lo);
        return 1;
    }
    if (lo==0u && hi==mask) return 1; /* destination unchanged */
    if (l<0) l=0;
    if (t<0) t=0;
    if (r>(long)dst->surface.width) r=dst->surface.width;
    if (b>(long)dst->surface.height) b=dst->surface.height;
    if (l>=r || t>=b) return 1;
    if(rg_gdi_plane_blit(dst,0,(unsigned)l,(unsigned)t,0,0,
                  (unsigned)(r-l),(unsigned)(b-t),code,0,pattern,0,0)) return 1;
    for (y=t;y<b;++y) for (x=l;x<r;++x) {
        if (!rg_get_pixel(dst,(int)x,(int)y,&old)) return 0;
        dst->ops.pixel(dst,(int)x,(int)y,(old & hi) | (~old & lo));
    }
    return 1;
}

/* One shared traversal for nonuniform solid patterns, tiles and explicit
 * translations. Keep the established binary and uniform-fill fast paths. */


int rg_gdi_blit_resolved(RG_Device *dst, RG_Device *src,
                        int dx,int dy,int sx,int sy,int width,int height,
                        unsigned long win_rop,rg_pixel pattern,
                        const RG_Brush *tile,rg_pixel text_color,
                        rg_pixel background_color)
{
    unsigned code=rg_gdi_rop3_code(win_rop), truth;
    rg_pixel mask;
    if (!dst || width<=0 || height<=0 || !dst->surface.pixel_ops) return 0;
    if (tile && rg_gdi_rop3_to_rop2(code)<0)
        return rg_gdi_blit_tile(dst,src,dx,dy,sx,sy,width,height,
                                win_rop,tile,text_color,background_color);
    mask=dst->surface.pixel_ops->mask;
    if (pattern>mask) return 0;
    if ((code&0x33u)==((code>>2)&0x33u))
        return rg_gdi_blit_solid(dst,dx,dy,width,height,win_rop,pattern);
    if (rg_gdi_rop3_to_rop2(code)>=0)
        return rg_gdi_blit_color(dst,src,dx,dy,sx,sy,width,height,
                                 win_rop,text_color,background_color);
    /* Uniform pattern bits reduce to a binary truth table. */
    if (pattern==0u || pattern==mask) {
        truth=pattern?code>>4:code&15u;
        return rg_gdi_blit_color(dst,src,dx,dy,sx,sy,width,height,
            (unsigned long)(truth|(truth<<4))<<16,text_color,background_color);
    }
    return blit_pixels(dst,src,dx,dy,sx,sy,width,height,win_rop,0,
                       text_color,background_color,pattern,0,0);
}

int rg_gdi_blit_pattern(RG_Device *dst, RG_Device *src,
                        int dx,int dy,int sx,int sy,int width,int height,
                        unsigned long win_rop,rg_pixel pattern,
                        rg_pixel text_color,rg_pixel background_color)
{
    return rg_gdi_blit_resolved(dst,src,dx,dy,sx,sy,width,height,
                                 win_rop,pattern,0,text_color,background_color);
}

/* Shared clipped, overlap-safe ROP3 loop. Translation is optional. */
static int blit_pixels(RG_Device *dst, RG_Device *src,
                     int dx,int dy,int sx,int sy,int width,int height,
                     unsigned long win_rop,const RG_Brush *brush,
                     rg_pixel text_color,rg_pixel background_color,
                     rg_pixel solid, RG_SourceTranslateFn translate,
                     const void *context)
{
    unsigned code=rg_gdi_rop3_code(win_rop), i;
    rg_pixel mask, converted, pattern;
    int uses_source=(code&0x33u)!=((code>>2)&0x33u);
    long l=0,t=0,r=width,b=height,q,x,y,x0,x1,xs,y0,y1,ys;
    RG_PixelFormat df,sf;
    rg_pixel old,from;
    if (!dst || width<=0 || height<=0 || !dst->ops.pixel ||
        !dst->surface.width || !dst->surface.height ||
        (!dst->surface.pixels && (!dst->vram.read_byte || !dst->vram.write_byte)) ||
        (brush && (brush->signature!=RG_BRUSH_SIGNATURE ||
        brush->style!=RG_BRUSH_PATTERN || brush->phase_x>7u || brush->phase_y>7u))) return 0;
    df=dst->surface.format;
    if (!dst->surface.pixel_ops ||
        (brush && brush->pattern_depth!=dst->surface.pixel_ops->bits_per_pixel)) return 0;
    mask=dst->surface.pixel_ops->mask;
    if (brush) {
        for (i=0;i<64u;++i) if (brush->tile[i]>mask) return 0;
    } else if (solid>mask) return 0;
    sf=df;
    if (uses_source) {
        if (!src || !src->surface.width || !src->surface.height ||
            (!src->surface.pixels && (!src->vram.read_byte || !src->vram.write_byte)) ||
            !src->surface.pixel_ops) return 0;
        sf=src->surface.format;
        if (!translate && !mask_colors_valid(dst,src,text_color,background_color))
            return 0;
        q=-(long)sx; if(l<q) l=q;
        q=-(long)sy; if(t<q) t=q;
        q=(long)src->surface.width-sx; if(r>q) r=q;
        q=(long)src->surface.height-sy; if(b>q) b=q;
    }
    q=-(long)dx; if(l<q) l=q;
    q=-(long)dy; if(t<q) t=q;
    q=(long)dst->surface.width-dx; if(r>q) r=q;
    q=(long)dst->surface.height-dy; if(b>q) b=q;
    if(l>=r || t>=b) return 1;
    if(!translate && rg_gdi_plane_blit(dst,uses_source?src:0,
        (unsigned)(dx+l),(unsigned)(dy+t),(unsigned)(sx+l),(unsigned)(sy+t),
        (unsigned)(r-l),(unsigned)(b-t),code,brush,solid,text_color,
        background_color)) return 1;
    /* Validate every translated source before any destination write. The
     * callback must be deterministic and its context stable during the blit.
     * Same-device overlap uses the normal memmove traversal below. */
    if (uses_source && translate) {
        for (y=t;y<b;++y) for (x=l;x<r;++x) {
            if (!rg_get_pixel(src,(int)(sx+x),(int)(sy+y),&from) ||
                !translate(context,from,&converted) || converted>mask) return 0;
        }
    }
    if(uses_source && dst==src && dy>sy) { y0=b-1; y1=t-1; ys=-1; }
    else { y0=t; y1=b; ys=1; }
    if(uses_source && dst==src && dy==sy && dx>sx) { x0=r-1; x1=l-1; xs=-1; }
    else { x0=l; x1=r; xs=1; }
    for(y=y0;y!=y1;y+=ys) for(x=x0;x!=x1;x+=xs) {
        converted=0;
        if (uses_source) {
            if(!rg_get_pixel(src,(int)(sx+x),(int)(sy+y),&from)) return 0;
            if (translate) {
                if (!translate(context,from,&converted) || converted>mask) return 0;
            } else converted=mask_source_pixel(df,sf,from,text_color,background_color);
        }
        if(!rg_get_pixel(dst,(int)(dx+x),(int)(dy+y),&old)) return 0;
        pattern=brush?RG_BRUSH_TILE_AT(brush,(int)(dx+x),(int)(dy+y)):solid;
        dst->ops.pixel(dst,(int)(dx+x),(int)(dy+y),
            rg_gdi_rop3_pixel(code,pattern,converted,old,mask)&mask);
    }
    return 1;
}

int rg_gdi_blit_tile(RG_Device *dst, RG_Device *src,
                     int dx,int dy,int sx,int sy,int width,int height,
                     unsigned long win_rop,const RG_Brush *brush,
                     rg_pixel text_color,rg_pixel background_color)
{
    if (!brush) return 0;
    return blit_pixels(dst,src,dx,dy,sx,sy,width,height,win_rop,brush,
                       text_color,background_color,0,0,0);
}

int rg_gdi_blit_translated(RG_Device *dst, RG_Device *src,
                     int dx,int dy,int sx,int sy,int width,int height,
                     unsigned long win_rop,rg_pixel solid,const RG_Brush *brush,
                     RG_SourceTranslateFn translate,const void *context)
{
    unsigned code=rg_gdi_rop3_code(win_rop);
    if ((code&0x33u)==((code>>2)&0x33u)) {
        if (!brush) return rg_gdi_blit_solid(dst,dx,dy,width,height,win_rop,solid);
    } else if (!translate) return 0;
    return blit_pixels(dst,src,dx,dy,sx,sy,width,height,win_rop,brush,
                       0,0,solid,translate,context);
}
