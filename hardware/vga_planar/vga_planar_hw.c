#include "vga_planar_hw.h"
#include "rg_fixed16.h"
#include "rg_planar4_codec.h"
#include <string.h>

static rg_u8 in_port(PAL_VgaPlanarHardware *s,unsigned port)
{
    return s->io.ports.in_port(s->io.ports.cookie,port);
}
static void out_port(PAL_VgaPlanarHardware *s,unsigned port,rg_u8 val)
{
    s->io.ports.out_port(s->io.ports.cookie,port,val);
}
static rg_u8 reg_read(PAL_VgaPlanarHardware *s,unsigned port,unsigned index)
{
    rg_u8 old=in_port(s,port),value;
    out_port(s,port,(rg_u8)index);
    value=in_port(s,port+1u);
    out_port(s,port,old);
    return value;
}
static void reg_write(PAL_VgaPlanarHardware *s,unsigned port,unsigned index,
                      rg_u8 value)
{
    out_port(s,port,(rg_u8)index);
    out_port(s,port+1u,value);
}
static int organization(PAL_VgaPlanarHardware *s)
{
    unsigned crtc=(in_port(s,0x3ccu)&1u)?0x3d4u:0x3b4u;
    rg_u8 seq=reg_read(s,0x3c4u,4), gc5=reg_read(s,0x3ceu,5),
          gc6=reg_read(s,0x3ceu,6);
    rg_u8 c13=reg_read(s,crtc,0x13), c14=reg_read(s,crtc,0x14),
          c17=reg_read(s,crtc,0x17);
    /* Same mode organization tested in v0137/v0142. */
    return (seq&0x0cu)==4u && (gc5&0x7bu)==0u &&
           (gc6&0x0fu)==5u && c13==40u &&
           !(c14&0x60u) && (c17&0x40u);
}
static rg_u8 plane_read(void *ctx,unsigned plane,unsigned addr)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    reg_write(s,0x3ceu,4,(rg_u8)plane);
    return s->io.mem_read(s->io.ports.cookie,addr);
}
static void plane_write(void *ctx,unsigned plane,unsigned addr,rg_u8 value)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    reg_write(s,0x3c4u,2,(rg_u8)(1u<<plane));
    s->io.mem_write(s->io.ports.cookie,addr,value);
}
static int initialize(void *ctx)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    return s && !s->attempted && !s->active &&
           s->installed_bytes>=262144UL && s->io.ports.in_port &&
           s->io.ports.out_port && s->io.mem_read && s->io.mem_write &&
           s->io.set_mode12 && s->io.restore;
}
static int set_mode(void *ctx,RG_Mode *m)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    if(!initialize(ctx) || !m || m->width!=640u || m->height!=480u ||
       m->format!=RG_FMT_INDEX4) return 0;
    /* Mark BEFORE the platform attempt: failure may have changed mode. */
    s->attempted=1;
    s->startup_stage=PAL_VGA_PLANAR_BIOS;
    if(!s->io.set_mode12(s->io.ports.cookie)) return 0;
    s->startup_stage=PAL_VGA_PLANAR_LAYOUT;
    if(!organization(s)) return 0;
    s->startup_stage=PAL_VGA_PLANAR_REGISTERS;
    reg_write(s,0x3ceu,1,0);
    reg_write(s,0x3ceu,3,0);
    reg_write(s,0x3ceu,8,255);
    if(reg_read(s,0x3ceu,1)!=0 || reg_read(s,0x3ceu,3)!=0 ||
       reg_read(s,0x3ceu,8)!=255) return 0;
    s->startup_stage=PAL_VGA_PLANAR_PALETTE;
    if(pal_vga_palette_program(&s->io.ports,rg_fixed16_reference_table(),
                              &s->palette)!=1) return 0;
    s->startup_stage=PAL_VGA_PLANAR_STORAGE;
    if(!pal_planar4_prepare(&s->storage,640,480,s,plane_read,plane_write))
        return 0;
    m->stride=320UL; m->capacity=s->storage.logical_bytes;
    s->startup_stage=PAL_VGA_PLANAR_OK;
    s->active=1;
    return 1;
}
static rg_u8 read_byte(void *ctx,rg_offset off)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    return s->active?pal_planar4_read_byte(&s->storage,off):0;
}
static void write_byte(void *ctx,rg_offset off,rg_u8 v)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    if(s->active) pal_planar4_write_byte(&s->storage,off,v);
}
/* Aligned groups of four logical bytes represent one aperture byte in
 * each plane. Select a plane once for the whole interior, not per pixel.
 * The scalar bridge handles partial groups; full groups overwrite every
 * bit and require no destination reads. No register cache crosses calls. */
static void read_block(void *ctx,rg_offset off,rg_u8 *out,unsigned n)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    unsigned plane,groups,g,addr,raw;
    if(!s->active || !out || off>s->storage.logical_bytes ||
       (rg_offset)n>s->storage.logical_bytes-off) return;
    while(n && (off&3UL)) {
        *out++=read_byte(s,off++); --n;
    }
    groups=n/4u;
    addr=(unsigned)(off>>2);
    if(groups) {
        memset(out,0,groups*4u);
        for(plane=0;plane<4u;++plane) {
            reg_write(s,0x3ceu,4,(rg_u8)plane);
            for(g=0;g<groups;++g) {
                raw=s->io.mem_read(s->io.ports.cookie,addr+g);
                rg_planar4_merge(out+4u*g,plane,raw);
            }
        }
        off+=(rg_offset)groups*4UL; out+=groups*4u; n-=groups*4u;
    }
    while(n) { *out++=read_byte(s,off++); --n; }
}

static void write_block(void *ctx,rg_offset off,const rg_u8 *in,unsigned n)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    unsigned plane,groups,g,addr;
    if(!s->active || !in || off>s->storage.logical_bytes ||
       (rg_offset)n>s->storage.logical_bytes-off) return;
    while(n && (off&3UL)) {
        write_byte(s,off++,*in++); --n;
    }
    groups=n/4u;
    addr=(unsigned)(off>>2);
    if(groups) {
        for(plane=0;plane<4u;++plane) {
            reg_write(s,0x3c4u,2,(rg_u8)(1u<<plane));
            for(g=0;g<groups;++g) {
                s->io.mem_write(s->io.ports.cookie,addr+g,
                                rg_planar4_extract(in+4u*g,plane));
            }
        }
        off+=(rg_offset)groups*4UL; in+=groups*4u; n-=groups*4u;
    }
    while(n) { write_byte(s,off++,*in++); --n; }
}

/* Solid color COPY, already the shared renderer's fill override. The
 * VGA mode-0 register setup is unchanged: software masks the two edge
 * bytes, and full aperture bytes need no latch read. Preserve every
 * neighbor pixel and avoid changing VGA write mode or set/reset state. */
static void fill(RG_Device *d,int x,int y,int w,int h,rg_pixel color)
{
    PAL_VgaPlanarHardware *s;
    long l=x,t=y,r=l+(long)w,b=t+(long)h;
    unsigned first,last,edge_l,edge_r,plane,row,addr,k,mask,old,v;
    if(!d || !d->card_data || d->surface.format!=RG_FMT_INDEX4 ||
       w<=0 || h<=0 || color>15UL) return;
    s=(PAL_VgaPlanarHardware *)d->card_data;
    if(!s->active) return;
    if(l<0) l=0;
    if(t<0) t=0;
    if(r>(long)d->surface.width) r=d->surface.width;
    if(b>(long)d->surface.height) b=d->surface.height;
    if(l>=r || t>=b) return;
    first=(unsigned)l/8u; last=(unsigned)(r-1)/8u;
    edge_l=255u>>((unsigned)l&7u);
    edge_r=255u<<(7u-((unsigned)(r-1)&7u));
    for(plane=0;plane<4u;++plane) {
        v=(color&(1UL<<plane))?255u:0u;
        reg_write(s,0x3ceu,4,(rg_u8)plane);
        reg_write(s,0x3c4u,2,(rg_u8)(1u<<plane));
        for(row=(unsigned)t;row<(unsigned)b;++row) {
            addr=row*80u;
            for(k=first;k<=last;++k) {
                mask=255u;
                if(k==first) mask&=edge_l;
                if(k==last) mask&=edge_r;
                if(mask==255u) s->io.mem_write(s->io.ports.cookie,addr+k,(rg_u8)v);
                else {
                    old=s->io.mem_read(s->io.ports.cookie,addr+k);
                    s->io.mem_write(s->io.ports.cookie,addr+k,(rg_u8)((old&~mask)|(v&mask)));
                }
            }
        }
    }
}
static void install_accel(void *ctx,RG_Device *d)
{
    (void)ctx;
    d->read_block=read_block;
    d->write_block=write_block;
    d->ops.fill=fill;
}

static void shutdown(void *ctx)
{
    PAL_VgaPlanarHardware *s=(PAL_VgaPlanarHardware *)ctx;
    unsigned attempted=s->attempted;
    /* Invalidate access before calling platform restore. */
    s->active=0; s->attempted=0;
    memset(&s->storage,0,sizeof(s->storage));
    if(attempted) s->io.restore(s->io.ports.cookie);
}
void pal_vga_planar_setup(PAL_VgaPlanarHardware *s,PAL_VgaPlanarPort io,
                          unsigned long installed_bytes)
{
    memset(s,0,sizeof(*s));
    s->io=io;
    s->installed_bytes=installed_bytes;
}
void pal_vga_planar_make_hardware(PAL_VgaPlanarHardware *s,RG_Hardware *hw)
{
    hw->context=s;
    hw->initialize=initialize;
    hw->set_mode=set_mode;
    hw->shutdown=shutdown;
    hw->read_byte=read_byte;
    hw->write_byte=write_byte;
    /* Fixed palette deliberately cannot be modified through rg_hw_palette. */
    hw->set_palette=0;
    hw->install_accel=install_accel;
}
