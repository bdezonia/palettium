#include <stddef.h>
#include "pal_ddi_objects.h"

/* Fixed16 policy binding; no realization or tile duplication. */
static int fixed_color_info(const void *ctx,PAL_U32 input,int forward,
                             rg_pixel *logical,rg_pixel *physical)
{
    if(forward)
        return pal_fixed16_to_pixel((const RG_ColorModel *)ctx,input,logical,physical);
    return pal_fixed16_from_pixel((const RG_ColorModel *)ctx,input,logical);
}
static int fixed_bg(const void *ctx,PAL_U32 input,rg_pixel *out)
{
    (void)ctx;
    if(input>15UL) return 0;
    *out=input;return 1;
}
static int fixed_mono(const void *ctx,rg_pixel raw,unsigned *out)
{
    RG_RGBA c;
    if(!rg_color_decode((const RG_ColorModel *)ctx,raw,&c)) return 0;
    *out=((unsigned)c.red+c.green+c.blue>=383u);return 1;
}

int pal_ddi_policy_fixed16(PAL_ObjectPolicy *p,const RG_ColorModel *model)
{
    if(!p || !model || model->format!=RG_FMT_INDEX4 || model->mask!=15UL ||
       !model->decode || !model->encode) return 0;
    p->format=RG_FMT_INDEX4;p->context=model;
    p->color_info=fixed_color_info;p->background=fixed_bg;p->logical_index=fixed_bg;p->mono=fixed_mono;return 1;
}
