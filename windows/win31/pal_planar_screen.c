#include <string.h>
#include "pal_planar_screen.h"
#include "pal_ddi_objects.h"
#include "rg_gdi_rop.h"

int pal_planar_pd_prepare(PAL_PDEVICE *pd,unsigned width,unsigned height,
                           unsigned pitch)
{
    PAL_PDEVICE t;
    if(!pd || !pal_pd_layout_ok() || width!=640u || height!=480u ||
       pitch!=320u) return 0;
    memset(&t,0,sizeof(t));
    t.type=PAL_PD_DISPLAY_TYPE; t.bytes=(PAL_U16)sizeof(t);
    t.state=PAL_PD_READY; t.width=(PAL_U16)width;
    t.height=(PAL_U16)height; t.pitch=(PAL_U16)pitch; t.bpp=4u;
    t.magic=PAL_PD_MAGIC;
    *pd=t;
    return 1;
}

int pal_planar_pd_valid(const PAL_PDEVICE *pd)
{
    return pd && pal_pd_layout_ok() && pd->type==PAL_PD_DISPLAY_TYPE &&
           pd->bytes==sizeof(*pd) && pd->magic==PAL_PD_MAGIC &&
           !pd->reserved && pd->bpp==4u && pd->width==640u &&
           pd->height==480u && pd->pitch==320u &&
           (pd->state==PAL_PD_READY || pd->state==PAL_PD_ACTIVE);
}

int pal_planar_screen_candidate(PAL_GDIINFO *info)
{
    return pal_pd_layout_ok() &&
           pal_display_candidate(info,PAL_DISPLAY_PLANAR16,640,480,
                                 (unsigned)sizeof(PAL_PDEVICE));
}

static int device_ok(const RG_Device *d)
{
    return d->surface.width==640u && d->surface.height==480u &&
           d->surface.stride==320UL && d->surface.capacity==153600UL &&
           d->surface.format==RG_FMT_INDEX4 &&
           d->surface.pixel_ops==rg_pixel_ops_for_format(RG_FMT_INDEX4) &&
           !d->surface.pixels && d->vram.read_byte && d->vram.write_byte &&
           d->ops.pixel;
}

int pal_planar_screen_start(PAL_PlanarScreen *h,RG_Hardware *hw,PAL_U32 token,
                            PAL_PlanarPublish publish,void *cookie)
{
    PAL_PDEVICE image;
    RG_Mode mode;
    if(!h || !hw || !publish || !token || h->running || h->binding.active ||
       !hw->shutdown || hw->set_palette || !pal_planar_pd_prepare(&image,640,480,320)) return 0;
    /* The hardware contract establishes and verifies the fixed palette
     * inside set_mode. No dynamic palette setup or host hardware guesses. */
    if(!pal_fixed16_model(&h->colors,pal_vga_reference_table())) return 0;
    mode.width=640; mode.height=480; mode.format=RG_FMT_INDEX4;
    mode.stride=0; mode.capacity=0;
    if(!rg_hw_open(&h->binding,&h->device,hw,&mode)) return 0;
    if(!device_ok(&h->device)) goto fail;
    image.state=PAL_PD_ACTIVE;
    /* running remains false; callbacks cannot resolve the screen token
     * until the platform's atomic PDEVICE copy has succeeded. */
    if(!publish(cookie,&image)) goto fail;
    h->pdevice=image; h->token=token; h->running=1;
    return 1;
fail:
    rg_hw_close(&h->binding);
    return 0;
}

void pal_planar_screen_stop(PAL_PlanarScreen *h)
{
    if(!h || !h->running) return;
    h->running=0; h->token=0;
    memset(&h->pdevice,0,sizeof(h->pdevice));
    rg_hw_close(&h->binding);
}

RG_Device *pal_planar_screen_device(PAL_PlanarScreen *h,PAL_U32 token)
{
    if(!h || !h->running || !token || h->token!=token ||
       !pal_planar_pd_valid(&h->pdevice) || h->pdevice.state!=PAL_PD_ACTIVE ||
       !h->binding.active || h->binding.device!=&h->device ||
       !h->binding.hardware || !device_ok(&h->device)) return 0;
    return &h->device;
}

int pal_planar_screen_snapshot(PAL_PlanarScreen *h,PAL_U32 token,
                               PAL_PDEVICE *image)
{
    if(!image || !pal_planar_screen_device(h,token)) return 0;
    *image=h->pdevice;
    return 1;
}

int pal_planar_screen_colorinfo(PAL_PlanarScreen *h,PAL_U32 token,PAL_U32 color,
                                PAL_U32 *physical,PAL_U32 *logical)
{
    PAL_ObjectPolicy policy;
    rg_pixel rgb,index=0;
    if(!logical || physical==logical || !pal_planar_screen_device(h,token) ||
       !pal_ddi_policy_fixed16(&policy,&h->colors) ||
       !pal_ddi_color_info(&policy,policy.format,color,physical!=0,&rgb,&index))
        return 0;
    *logical=(PAL_U32)rgb;
    if(physical) *physical=(PAL_U32)index;
    return 1;
}

int pal_planar_screen_pixel(PAL_PlanarScreen *h,PAL_U32 token,int x,int y,
                             PAL_U32 color,unsigned rop2,PAL_U32 *result)
{
    RG_Device *d=pal_planar_screen_device(h,token);
    rg_pixel value;
    if(!d || !result || !rg_gdi_pixel(d,x,y,(rg_pixel)color,rop2,&value)) return 0;
    *result=(PAL_U32)value;
    return 1;
}

int pal_planar_screen_scanlr(PAL_PlanarScreen *h,PAL_U32 token,int x,int y,
                             PAL_U32 color,unsigned style,int *found)
{
    RG_Device *d=pal_planar_screen_device(h,token);
    return d && rg_gdi_scanlr(d,x,y,(rg_pixel)color,style,found);
}
