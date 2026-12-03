#include "planar4.h"

/* Four packed logical bytes correspond to eight pixels at one physical
 * address in every plane. VGA bit 7 is the leftmost pixel. */
rg_u8 pal_planar4_read_byte(void *context, rg_offset off)
{
    PAL_Planar4 *p=(PAL_Planar4 *)context;
    unsigned i, shift, address, value=0;
    if (!p || !p->read_plane || off>=p->logical_bytes) return 0;
    address=(unsigned)(off>>2);
    shift=6u-2u*(unsigned)(off&3UL);
    for (i=0;i<4u;++i) {
        unsigned bits=(p->read_plane(p->cookie,i,address)>>shift)&3u;
        value|=((bits&2u)<<(i+3u)) | ((bits&1u)<<i);
    }
    return (rg_u8)value;
}
void pal_planar4_write_byte(void *context, rg_offset off, rg_u8 value)
{
    PAL_Planar4 *p=(PAL_Planar4 *)context;
    unsigned i, shift, address, mask;
    if (!p || !p->read_plane || !p->write_plane || off>=p->logical_bytes) return;
    address=(unsigned)(off>>2);
    shift=6u-2u*(unsigned)(off&3UL);
    mask=3u<<shift;
    for (i=0;i<4u;++i) {
        unsigned old=p->read_plane(p->cookie,i,address);
        unsigned bits=((value>>(i+3u))&2u) | ((value>>i)&1u);
        unsigned updated=(old&~mask)|(bits<<shift);
        if (old!=updated)
            p->write_plane(p->cookie,i,address,(rg_u8)updated);
    }
}
int pal_planar4_prepare(PAL_Planar4 *p, unsigned width,
                        unsigned height, void *cookie, PAL_PlaneRead read,
                        PAL_PlaneWrite write)
{
    rg_offset pitch;
    if (!p || !read || !write || !width || width>32767u ||
        (width&7u) || !height || height>32767u) return 0;
    pitch=(rg_offset)width/8UL;
    if ((rg_offset)height>65536UL/pitch) return 0;
    p->cookie=cookie; p->read_plane=read; p->write_plane=write;
    p->logical_bytes=pitch*height*4UL;
    return 1;
}

int pal_planar4_bind(PAL_Planar4 *p, RG_Device *dev, unsigned width,
                     unsigned height, void *cookie, PAL_PlaneRead read,
                     PAL_PlaneWrite write)
{
    PAL_Planar4 t;
    RG_VramOps ops;
    if (!p || !dev || !pal_planar4_prepare(&t,width,height,cookie,read,write))
        return 0;
    ops.read_byte=pal_planar4_read_byte;
    ops.write_byte=pal_planar4_write_byte;
    if (!rg_init_vram(dev,width,height,(rg_offset)width/2UL,t.logical_bytes,
                      RG_FMT_INDEX4,ops,p)) return 0;
    *p=t;
    return 1;
}
