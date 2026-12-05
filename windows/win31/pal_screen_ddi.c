#include <string.h>
#include "pal_screen_ddi.h"
#include "rg_gdi_rop.h"

int pal_screen_ddi_attach(PAL_ScreenDDI *bridge, PAL_PDEVICE *pd,
                          RG_Device *device, PAL_U32 far_token)
{
    if (!bridge || !pd || !device || !far_token ||
        !pal_pd_valid(pd) || pd->state != PAL_PD_ACTIVE ||
        rg_pixel_bits(device->surface.format)!=pd->bpp ||
        !rg_win31_screen_bind(&bridge->screen, device,
                              pd->width, pd->height, pd->pitch)) return 0;
    bridge->pdevice = pd;
    bridge->screen_token = far_token;
    bridge->installed = 1;
    return 1;
}

void pal_screen_ddi_detach(PAL_ScreenDDI *bridge)
{
    if (!bridge) return;
    rg_win31_screen_deactivate(&bridge->screen);
    bridge->installed = 0;
    bridge->screen_token = 0;
    bridge->pdevice = 0;
}

/* One token/format/geometry check for all screen operations. */
RG_Device *pal_screen_ddi_device(PAL_ScreenDDI *bridge,PAL_U32 token)
{
    RG_Device *d;
    PAL_PDEVICE *pd;
    if (!bridge || !bridge->installed || !token ||
        token!=bridge->screen_token || !bridge->screen.active ||
        !bridge->screen.device || !pal_pd_valid(bridge->pdevice)) return 0;
    pd=bridge->pdevice; d=bridge->screen.device;
    if (pd->state!=PAL_PD_ACTIVE ||
        pd->width!=bridge->screen.width || pd->height!=bridge->screen.height ||
        pd->pitch!=bridge->screen.pitch ||
        pd->width!=d->surface.width || pd->height!=d->surface.height ||
        pd->pitch!=d->surface.stride ||
        rg_pixel_bits(d->surface.format)!=pd->bpp ||
        !d->surface.pixel_ops ||
        d->surface.pixel_ops!=rg_pixel_ops_for_format(d->surface.format) ||
        (pd->bpp==4u && d->surface.capacity!=153600UL)) return 0;
    return d;
}

int pal_screen_ddi_bitblt(PAL_ScreenDDI *bridge,
                          PAL_U32 dst_token, int dx, int dy,
                          PAL_U32 src_token, int sx, int sy,
                          int width, int height, unsigned long rop)
{
    if (src_token!=dst_token || !pal_screen_ddi_device(bridge,dst_token))
        return 0;
    return rg_win31_screen_bitblt(&bridge->screen,&bridge->screen,
                                 dx,dy,sx,sy,width,height,rop);
}

int pal_screen_ddi_pixel(PAL_ScreenDDI *bridge, PAL_U32 token,
                         int x,int y,PAL_U32 color,unsigned rop2,PAL_U32 *result)
{
    RG_Device *d=pal_screen_ddi_device(bridge,token);
    rg_pixel value;
    if (!d || !result || !rg_gdi_pixel(d,x,y,(rg_pixel)color,rop2,&value)) return 0;
    *result=(PAL_U32)value;
    return 1;
}
int pal_screen_ddi_scanlr(PAL_ScreenDDI *bridge,PAL_U32 token,
                         int x,int y,PAL_U32 color,unsigned style,int *found)
{
    RG_Device *d=pal_screen_ddi_device(bridge,token);
    return d && rg_gdi_scanlr(d,x,y,(rg_pixel)color,style,found);
}
