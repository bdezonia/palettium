#include "rg_gdi_blit.h"
#include "rg_gdi_rop.h"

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
    dst->ops.blit(dst, src, dx, dy, sx, sy, width, height, (unsigned)rop2);
    return 1;
}

unsigned rg_gdi_mono_color(rg_pixel physical, rg_pixel background_color)
{
    return physical == background_color ? 1u : 0u;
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
    /* Same-format raw blits do not require color translation. Preserve
     * legacy color argument validation for the current 1/8bpp DDI. */
    if ((df==RG_FMT_INDEX1 || df==RG_FMT_INDEX8) &&
        (text_color>255UL || background_color>255UL)) return 0;
    if (df != sf && !((df==RG_FMT_INDEX1 && sf==RG_FMT_INDEX8) ||
                      (df==RG_FMT_INDEX8 && sf==RG_FMT_INDEX1))) return 0;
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
    for (y=t; y<b; ++y) for (x=l; x<r; ++x) {
        if (!rg_get_pixel(src, sx+(int)x, sy+(int)y, &from)) return 0;
        if (sf == RG_FMT_INDEX1)
            converted=from ? background_color : text_color;
        else
            converted=rg_gdi_mono_color(from,background_color);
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
    for (y=t;y<b;++y) for (x=l;x<r;++x) {
        if (!rg_get_pixel(dst,(int)x,(int)y,&old)) return 0;
        dst->ops.pixel(dst,(int)x,(int)y,(old & hi) | (~old & lo));
    }
    return 1;
}

/* Full ROP3 with a realized solid pattern. Existing binary and fill paths
 * remain available; mixed-bit patterns use a clipped, overlap-safe loop.
 * Callers must identify identical backing surfaces as the same device. */
int rg_gdi_blit_pattern(RG_Device *dst, RG_Device *src,
                        int dx,int dy,int sx,int sy,int width,int height,
                        unsigned long win_rop,rg_pixel pattern,
                        rg_pixel text_color,rg_pixel background_color)
{
    unsigned code=rg_gdi_rop3_code(win_rop), truth;
    rg_pixel mask, converted;
    RG_PixelFormat df,sf;
    long l=0,t=0,r=width,b=height,q,x,y,x0,x1,xs,y0,y1,ys;
    rg_pixel from,old;
    if (!dst || width<=0 || height<=0) return 0;
    df=dst->surface.format;
    if (!dst->surface.pixel_ops) return 0;
    mask=dst->surface.pixel_ops->mask;
    if (pattern>mask) return 0;
    if ((code&0x33u)==((code>>2)&0x33u))
        return rg_gdi_blit_solid(dst,dx,dy,width,height,win_rop,pattern);
    if (rg_gdi_rop3_to_rop2(code)>=0)
        return rg_gdi_blit_color(dst,src,dx,dy,sx,sy,width,height,
                                 win_rop,text_color,background_color);
    /* Uniform pattern bits reduce to a binary truth table without any
     * new per-pixel work. This includes every monochrome destination. */
    if (pattern==0u || pattern==mask) {
        truth=pattern?code>>4:code&15u;
        return rg_gdi_blit_color(dst,src,dx,dy,sx,sy,width,height,
            (unsigned long)(truth|(truth<<4))<<16,text_color,background_color);
    }
    if (!src || !dst->ops.pixel || !dst->surface.width || !dst->surface.height ||
        !src->surface.width || !src->surface.height ||
        (!dst->surface.pixels && (!dst->vram.read_byte || !dst->vram.write_byte)) ||
        (!src->surface.pixels && (!src->vram.read_byte || !src->vram.write_byte)) ||
        !src->surface.pixel_ops) return 0;
    sf=src->surface.format;
    if ((df==RG_FMT_INDEX1 || df==RG_FMT_INDEX8) &&
        (text_color>255UL || background_color>255UL)) return 0;
    if (df!=sf && !((df==RG_FMT_INDEX1 && sf==RG_FMT_INDEX8) ||
                     (df==RG_FMT_INDEX8 && sf==RG_FMT_INDEX1))) return 0;
    q=-(long)dx; if(l<q) l=q;
    q=-(long)sx; if(l<q) l=q;
    q=(long)dst->surface.width-dx; if(r>q) r=q;
    q=(long)src->surface.width-sx; if(r>q) r=q;
    q=-(long)dy; if(t<q) t=q;
    q=-(long)sy; if(t<q) t=q;
    q=(long)dst->surface.height-dy; if(b>q) b=q;
    q=(long)src->surface.height-sy; if(b>q) b=q;
    if(l>=r || t>=b) return 1;
    if(dst==src && dy>sy) { y0=b-1; y1=t-1; ys=-1; }
    else { y0=t; y1=b; ys=1; }
    if(dst==src && dy==sy && dx>sx) { x0=r-1; x1=l-1; xs=-1; }
    else { x0=l; x1=r; xs=1; }
    for(y=y0;y!=y1;y+=ys) for(x=x0;x!=x1;x+=xs) {
        if(!rg_get_pixel(src,(int)(sx+x),(int)(sy+y),&from) ||
           !rg_get_pixel(dst,(int)(dx+x),(int)(dy+y),&old)) return 0;
        converted=sf==RG_FMT_INDEX1 && sf!=df ?
            (from?background_color:text_color):from;
        dst->ops.pixel(dst,(int)(dx+x),(int)(dy+y),
            rg_gdi_rop3_pixel(code,pattern,converted,old,mask));
    }
    return 1;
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
            (!src->surface.pixels && !src->vram.read_byte) ||
            !src->surface.pixel_ops) return 0;
        sf=src->surface.format;
        if (!translate && (df==RG_FMT_INDEX1 || df==RG_FMT_INDEX8) &&
            (text_color>255UL || background_color>255UL)) return 0;
        if (!translate && sf!=df && !((sf==RG_FMT_INDEX1 && df==RG_FMT_INDEX8) ||
                        (sf==RG_FMT_INDEX8 && df==RG_FMT_INDEX1))) return 0;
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
            } else if (sf==df) converted=from;
            else if(sf==RG_FMT_INDEX1) converted=from?background_color:text_color;
            else converted=rg_gdi_mono_color(from,background_color);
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
