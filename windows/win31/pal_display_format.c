#include "pal_display_format.h"

static const PAL_DisplayFormat index8={RG_FMT_INDEX8,8u,1u,256u,1u};
static const PAL_DisplayFormat planar16={RG_FMT_INDEX4,1u,4u,16u,0u};

const PAL_DisplayFormat *pal_display_format(PAL_DisplayProfile profile)
{
    switch (profile) {
    case PAL_DISPLAY_INDEX8: return &index8;
    case PAL_DISPLAY_PLANAR16: return &planar16;
    default: return 0;
    }
}

int pal_display_candidate(PAL_GDIINFO *out,PAL_DisplayProfile profile,
                          unsigned width,unsigned height,unsigned bytes)
{
    const PAL_DisplayFormat *format=pal_display_format(profile);
    if (!format || !pal_win31_make_candidate(out,width,height,bytes)) return 0;
    if (!format->system_palette) {
        out->dpBitsPixel=(PAL_S16)format->ddi_bits_pixel;
        out->dpPlanes=(PAL_S16)format->ddi_planes;
        out->dpNumColors=(PAL_S16)format->color_count;
        out->dpNumPens=out->dpNumBrushes=out->dpNumColors;
        /* Do not inherit palette management or unimplemented planar
         * huge DDB/DIB routes. Geometry and basic raster fields are
         * candidate values only, not proof of live DDI support. */
        out->dpRaster &= (PAL_U16)~(PAL_RC_PALETTE | PAL_RC_BITMAP64 |
                                  PAL_RC_DI_BITMAP);
        out->dpPalColors=out->dpPalReserved=out->dpPalResolution=0;
    }
    return 1;
}

int pal_fixed16_model(RG_ColorModel *model,const RG_ColorTable *table)
{
    if (!table || table->count!=16u) return 0;
    return rg_color_model_table(model,RG_FMT_INDEX4,table);
}

static rg_pixel colorref(const RG_RGBA *c)
{
    return ((rg_pixel)c->blue<<16)|((rg_pixel)c->green<<8)|c->red;
}

int pal_fixed16_to_pixel(const RG_ColorModel *model,rg_pixel rgb,
                         rg_pixel *logical,rg_pixel *physical)
{
    RG_RGBA input,canonical;
    rg_pixel index;
    if (!model || model->format!=RG_FMT_INDEX4 || !logical || !physical ||
        logical==physical || rgb>0xffffffUL) return 0;
    input.red=(rg_u8)rgb;
    input.green=(rg_u8)(rgb>>8);
    input.blue=(rg_u8)(rgb>>16);
    input.alpha=255u;
    if (!rg_color_encode(model,&input,&index) || index>15UL ||
        !rg_color_decode(model,index,&canonical)) return 0;
    *logical=colorref(&canonical);
    *physical=index;
    return 1;
}

int pal_fixed16_from_pixel(const RG_ColorModel *model,rg_pixel physical,
                           rg_pixel *logical)
{
    RG_RGBA c;
    if (!model || model->format!=RG_FMT_INDEX4 || !logical ||
        physical>15UL || !rg_color_decode(model,physical,&c)) return 0;
    *logical=colorref(&c);
    return 1;
}

/* Raw public plane bit 0 = red, 1 = green, 2 = blue; 7 and 8
 * are the observed dark/light grays respectively. Not BIOS defaults. */
static const RG_RGBA vga_reference_entries[16] = {
    {0,0,0,255}, {128,0,0,255}, {0,128,0,255}, {128,128,0,255},
    {0,0,128,255}, {128,0,128,255}, {0,128,128,255}, {128,128,128,255},
    {192,192,192,255}, {255,0,0,255}, {0,255,0,255}, {255,255,0,255},
    {0,0,255,255}, {255,0,255,255}, {0,255,255,255}, {255,255,255,255}
};
static const RG_ColorTable vga_reference={vga_reference_entries,16u};

const RG_ColorTable *pal_vga_reference_table(void)
{
    return &vga_reference;
}

int pal_fixed16_ddi_color_info(const RG_ColorModel *model,PAL_U32 input,
                               PAL_U32 *physical,PAL_U32 *logical)
{
    rg_pixel rgb,index;
    if (!logical || physical==logical) return 0;
    if (physical) {
        if (!pal_fixed16_to_pixel(model,(rg_pixel)input,&rgb,&index)) return 0;
        *physical=(PAL_U32)index;
    } else if (!pal_fixed16_from_pixel(model,(rg_pixel)input,&rgb)) return 0;
    *logical=(PAL_U32)rgb;
    return 1;
}

int pal_fixed16_draw_colors(PAL_U32 background,PAL_U32 text,
                             rg_pixel *bg,rg_pixel *fg)
{
    if (!bg || !fg || bg==fg || background>15UL || text>15UL) return 0;
    *bg=(rg_pixel)background; *fg=(rg_pixel)text;
    return 1;
}
