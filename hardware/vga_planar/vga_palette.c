#include "vga_palette.h"

static void output(const PAL_VgaPaletteIo *io,unsigned port,rg_u8 value)
{
    io->out_port(io->cookie,port,value);
}
static rg_u8 input(const PAL_VgaPaletteIo *io,unsigned port)
{
    return io->in_port(io->cookie,port);
}
static unsigned status_port(const PAL_VgaPaletteIo *io)
{
    return input(io,0x3ccu)&1u?0x3dau:0x3bau;
}
/* Status read always resets AC index/data toggle. PAS=0 selects palette
 * access (display temporarily disabled); final PAS=1 restores scanout. */
static rg_u8 ac_read(const PAL_VgaPaletteIo *io,unsigned status,unsigned index)
{
    (void)input(io,status);
    output(io,0x3c0u,(rg_u8)index);
    return input(io,0x3c1u);
}
static void ac_write(const PAL_VgaPaletteIo *io,unsigned status,unsigned index,
                     rg_u8 value)
{
    (void)input(io,status);
    output(io,0x3c0u,(rg_u8)index);
    output(io,0x3c0u,value);
}
static void ac_enable(const PAL_VgaPaletteIo *io,unsigned status)
{
    (void)input(io,status);
    output(io,0x3c0u,0x20u);
    (void)input(io,status);
}
static int valid(const PAL_VgaPaletteIo *io,const RG_ColorTable *t,
                 PAL_VgaPaletteState *s)
{
    return io && io->in_port && io->out_port && t && t->entries &&
           t->count==16u && s;
}
static int mode_ok(rg_u8 mode)
{
    /* Graphics attribute bit set, no 8-bit pixel mode. */
    return (mode&0x41u)==1u;
}

int pal_vga_palette_verify(const PAL_VgaPaletteIo *io,const RG_ColorTable *t,
                           PAL_VgaPaletteState *s)
{
    unsigned status,i,j;
    int ok;
    if(!valid(io,t,s)) return 0;
    status=status_port(io);
    s->mode=ac_read(io,status,0x10u);
    s->plane_enable=ac_read(io,status,0x12u);
    s->color_select=ac_read(io,status,0x14u);
    for(i=0;i<16u;++i) s->attribute[i]=ac_read(io,status,i);
    ac_enable(io,status);
    /* Select DAC read index; then consume exactly 48 components.
     * A DAC index access also resets RAMDAC hidden-mask access counters.
     * Don't make repeated 3C6 reads or access hidden command registers. */
    output(io,0x3c7u,0);
    for(i=0;i<16u;++i)
        for(j=0;j<3u;++j) s->dac[i][j]=input(io,0x3c9u);
    output(io,0x3c8u,0);
    s->pixel_mask=input(io,0x3c6u);
    ok=mode_ok(s->mode) && !(s->mode&0x80u) &&
       (s->plane_enable&15u)==15u && !(s->color_select&15u) &&
       s->pixel_mask==255u;
    for(i=0;i<16u;++i) {
        const RG_RGBA *c=&t->entries[i];
        if((s->attribute[i]&63u)!=i ||
           s->dac[i][0]!=(c->red>>2) ||
           s->dac[i][1]!=(c->green>>2) ||
           s->dac[i][2]!=(c->blue>>2)) ok=0;
    }
    return ok?1:-1;
}

int pal_vga_palette_program(const PAL_VgaPaletteIo *io,const RG_ColorTable *t,
                            PAL_VgaPaletteState *s)
{
    unsigned status,i;
    rg_u8 mode,planes;
    if(!valid(io,t,s)) return 0;
    status=status_port(io);
    mode=ac_read(io,status,0x10u);
    if(!mode_ok(mode)) {
        ac_enable(io,status);
        return 0;
    }
    planes=ac_read(io,status,0x12u);
    ac_write(io,status,0x10u,(rg_u8)(mode&0x7fu));
    ac_write(io,status,0x12u,(rg_u8)(planes|15u));
    ac_write(io,status,0x14u,0);
    for(i=0;i<16u;++i) ac_write(io,status,i,(rg_u8)i);

    /* Identity AC mapping means raw nibble i selects DAC entry i. */
    output(io,0x3c8u,0);
    output(io,0x3c6u,255);
    output(io,0x3c8u,0);
    for(i=0;i<16u;++i) {
        const RG_RGBA *c=&t->entries[i];
        output(io,0x3c9u,(rg_u8)(c->red>>2));
        output(io,0x3c9u,(rg_u8)(c->green>>2));
        output(io,0x3c9u,(rg_u8)(c->blue>>2));
    }
    ac_enable(io,status);
    return pal_vga_palette_verify(io,t,s);
}
