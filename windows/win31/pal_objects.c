#include <stddef.h>
#include "pal_objects.h"

int pal_object_layout_ok(void)
{
    return sizeof(PAL_LogicalPen) == 10u &&
           offsetof(PAL_LogicalPen, width) == 2u &&
           offsetof(PAL_LogicalPen, color) == 6u &&
           sizeof(PAL_LogicalBrush) == 12u &&
           offsetof(PAL_LogicalBrush, color) == 2u &&
           offsetof(PAL_LogicalBrush, hatch) == 6u &&
           offsetof(PAL_LogicalBrush, background) == 8u &&
           sizeof(PAL_Rect16) == 8u &&
           sizeof(RG_PhysicalColor) == 4u &&
           sizeof(RG_Pen) == 12u && offsetof(RG_Pen,color) == 4u &&
           offsetof(RG_Pen,width) == 8u &&
           sizeof(RG_Brush) == 276u && offsetof(RG_Brush,foreground) == 4u &&
           offsetof(RG_Brush,background) == 8u && offsetof(RG_Brush,tile) == 20u;
}

int pal_object_background(const RG_Palette *palette, PAL_U32 specified,
                          unsigned *physical)
{
    unsigned index;
    if (!palette || !physical || !palette->initialized) return 0;
    if ((specified & 0xFFFF0000UL) == 0xFF000000UL) {
        index = (unsigned)(specified & 0xFFFFUL);
        if (!rg_palette_translate(palette, index, &index)) return 0;
    } else {
        if (specified >= 256UL) return 0;
        index = (unsigned)specified;
    }
    if (index >= 256u) return 0;
    *physical = index;
    return 1;
}

int pal_object_mono_color(const RG_Palette *palette, unsigned physical,
                          unsigned *bit)
{
    RG_Color rgb;
    unsigned sum;
    if (!bit || !rg_palette_get_entry(palette,physical,&rgb)) return 0;
    /* Match the existing monochrome ColorInfo nearest black/white policy.
     * The sum is bounded by 765 and fits even a Win16 unsigned int. */
    sum=(unsigned)rgb.red+(unsigned)rgb.green+(unsigned)rgb.blue;
    *bit=sum>=383u ? 1u : 0u;
    return 1;
}
