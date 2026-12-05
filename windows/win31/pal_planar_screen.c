#include "pal_planar_screen.h"

int pal_planar_pd_prepare(PAL_PDEVICE *pd,unsigned w,unsigned h,unsigned pitch)
{ return pal_pd_prepare_depth(pd,w,h,pitch,4u); }
int pal_planar_pd_valid(const PAL_PDEVICE *pd)
{ return pal_pd_valid(pd) && pd->bpp==4u; }
int pal_planar_screen_candidate(PAL_GDIINFO *info)
{ return pal_display_candidate(info,PAL_DISPLAY_PLANAR16,640,480,sizeof(PAL_PDEVICE)); }
int pal_planar_screen_start(PAL_PlanarScreen *h,RG_Hardware *hw,PAL_U32 token,
                            PAL_PlanarPublish publish,void *cookie)
{
    return publish && pal_screen_host_start_mode(h,hw,640,480,RG_FMT_INDEX4,
                                                 token,publish,cookie);
}
void pal_planar_screen_stop(PAL_PlanarScreen *h)
{ pal_screen_host_stop(h); }
RG_Device *pal_planar_screen_device(PAL_PlanarScreen *h,PAL_U32 token)
{
    return pal_screen_host_output_ready(h,token) && h->pdevice.bpp==4u ?
          &h->device : 0;
}
int pal_planar_screen_snapshot(PAL_PlanarScreen *h,PAL_U32 token,PAL_PDEVICE *pd)
{ return pal_screen_host_gdi_snapshot(h,token,pd); }
int pal_planar_screen_colorinfo(PAL_PlanarScreen *h,PAL_U32 token,PAL_U32 color,
                              PAL_U32 *physical,PAL_U32 *logical)
{ return pal_screen_host_colorinfo(h,token,color,physical!=0,logical,physical); }
int pal_planar_screen_pixel(PAL_PlanarScreen *h,PAL_U32 token,int x,int y,
                           PAL_U32 color,unsigned rop2,PAL_U32 *result)
{ return pal_screen_host_pixel(h,token,x,y,color,rop2,result); }
int pal_planar_screen_scanlr(PAL_PlanarScreen *h,PAL_U32 token,int x,int y,
                            PAL_U32 color,unsigned style,int *found)
{ return pal_screen_host_scanlr(h,token,x,y,color,style,found); }
