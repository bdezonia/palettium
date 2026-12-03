#include "rg_fixed16.h"

/* Raw public plane bit 0 = red, 1 = green, 2 = blue; 7 and 8
 * are the observed dark/light grays respectively. Not BIOS defaults. */
static const RG_RGBA vga_reference_entries[16] = {
    {0,0,0,255}, {128,0,0,255}, {0,128,0,255}, {128,128,0,255},
    {0,0,128,255}, {128,0,128,255}, {0,128,128,255}, {128,128,128,255},
    {192,192,192,255}, {255,0,0,255}, {0,255,0,255}, {255,255,0,255},
    {0,0,255,255}, {255,0,255,255}, {0,255,255,255}, {255,255,255,255}
};
static const RG_ColorTable vga_reference={vga_reference_entries,16u};

const RG_ColorTable *rg_fixed16_reference_table(void)
{
    return &vga_reference;
}

