#ifndef PAL_PLANAR_SCREEN_H
#define PAL_PLANAR_SCREEN_H
#include "pal_display_format.h"
#include "rg_hardware.h"

/* Staged planar host. Deliberately separate from the live INDEX8 host
 * and its validator, so old native DDI cannot admit a 4bpp PDEVICE.
 * Caller zero-initializes before first use, owns it throughout session.
 * No far pointers or port access. Do NOT link/advertise natively yet. */
typedef struct PAL_PlanarScreen {
    PAL_PDEVICE pdevice;
    RG_Device device;
    RG_HwBinding binding;
    RG_ColorModel colors;
    PAL_U32 token;
    unsigned running;
} PAL_PlanarScreen;
typedef int (*PAL_PlanarPublish)(void *,const PAL_PDEVICE *);

/* Profile-specific candidate; exact 640x480 logical 320 pitch only.
 * Reuse existing private 20-byte ABI; bpp=4, not 1 (GDI plane count
 * belongs to GDIINFO). Live pal_pd_valid continues refusing this. */
int pal_planar_pd_prepare(PAL_PDEVICE *,unsigned,unsigned,unsigned);
int pal_planar_pd_valid(const PAL_PDEVICE *);
int pal_planar_screen_candidate(PAL_GDIINFO *);

/* Mode owner must supply separately authorized hardware. publish must
 * copy the PDEVICE to caller-owned GDI storage atomically, leaving it
 * unchanged on failure. No usable screen is published before commit.
 * No native Enable/VDD authorization conferred by this module. */
int pal_planar_screen_start(PAL_PlanarScreen *,RG_Hardware *,PAL_U32,
                            PAL_PlanarPublish,void *);
void pal_planar_screen_stop(PAL_PlanarScreen *);
int pal_planar_screen_snapshot(PAL_PlanarScreen *,PAL_U32,PAL_PDEVICE *);
/* Resolve only the exact installed token to a valid drawable screen.
 * The returned pointer is borrowed until stop. No raw DDI operand
 * pointers are dereferenced. */
RG_Device *pal_planar_screen_device(PAL_PlanarScreen *,PAL_U32);
int pal_planar_screen_colorinfo(PAL_PlanarScreen *,PAL_U32,PAL_U32,
                                PAL_U32 *,PAL_U32 *);
int pal_planar_screen_pixel(PAL_PlanarScreen *,PAL_U32,int,int,PAL_U32,
                             unsigned,PAL_U32 *);
int pal_planar_screen_scanlr(PAL_PlanarScreen *,PAL_U32,int,int,PAL_U32,
                              unsigned,int *);
#endif
