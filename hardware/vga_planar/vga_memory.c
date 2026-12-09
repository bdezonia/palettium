/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_memory.h"
#include <string.h>

static int regs_ready(const PAL_VgaRegisterState *r)
{
    return r && r->valid && (r->misc&2u) && (r->seq[0]&3u)==3u &&
           (r->seq[4]&2u);
}
static int address_ready(const PAL_VgaMemAddress *a)
{
    return a && a->read_plane<4u && !(a->write_planes&~15u);
}
static int capacity_ready(rg_offset cap)
{
    return cap && !(cap%PAL_VGA_MEMORY_BYTES) && cap<=16UL*PAL_VGA_MEMORY_BYTES;
}
int pal_vga_memory_sequential(const PAL_VgaRegisterState *r,rg_offset cap,
                               rg_offset phys,unsigned page,PAL_VgaMemAddress *a)
{
    if(!a || !regs_ready(r) || !capacity_ready(cap) ||
       (r->seq[4]&14u)!=6u || (r->gc[5]&16u) || (r->gc[6]&14u)!=4u ||
       phys<0xa0000UL || phys>=0xb0000UL ||
       (rg_offset)page>=cap/PAL_VGA_MEMORY_BYTES) return 0;
    a->address=(rg_offset)page*PAL_VGA_PLANE_BYTES+phys-0xa0000UL;
    a->read_plane=r->gc[4]&3u;
    a->write_planes=15u;
    return 1;
}
int pal_vga_memory_location(const PAL_VgaRegisterState *r,rg_offset cap,
                            rg_offset phys,PAL_VgaLocationLayout layout,
                            PAL_VgaMemLocation *loc)
{
    rg_offset off;
    PAL_VgaMemLocation next;
    if(!loc || !regs_ready(r) || !capacity_ready(cap)) return 0;
    if(layout==PAL_VGA_LOCATION_ODD_ALIGNED) {
        if((r->seq[4]&14u)!=2u || !(r->gc[5]&16u) ||
           (r->gc[6]&15u)!=14u || phys<0xb8000UL || phys>=0xc0000UL)
            return 0;
        off=phys-0xb8000UL;
        next.row=off&~1UL;
        next.read_plane=(r->gc[4]&2u)|(unsigned)(off&1UL);
        next.write_candidates=(off&1UL)?10u:5u;
    } else if(layout==PAL_VGA_LOCATION_CHAIN_ALIGNED ||
              layout==PAL_VGA_LOCATION_CHAIN_PACKED) {
        if((r->seq[4]&14u)!=14u || (r->gc[5]&16u) ||
           (r->gc[6]&15u)!=5u || phys<0xa0000UL || phys>=0xb0000UL)
            return 0;
        off=phys-0xa0000UL;
        next.row=layout==PAL_VGA_LOCATION_CHAIN_PACKED?off>>2:off&~3UL;
        next.read_plane=(unsigned)(off&3UL);
        next.write_candidates=1u<<next.read_plane;
    } else return 0;
    if(next.row>=cap/4UL) return 0;
    *loc=next;
    return 1;
}

int pal_vga_memory_route(const PAL_VgaRegisterState *r,rg_offset cap,
                         rg_offset phys,PAL_VgaLocationLayout layout,PAL_VgaCpuRoute *route)
{
    PAL_VgaMemLocation loc;
    PAL_VgaCpuRoute next;
    if(!route || !pal_vga_memory_location(r,cap,phys,layout,&loc)) return 0;
    next.byte.address=loc.row;
    next.byte.read_plane=loc.read_plane;
    next.byte.write_planes=loc.write_candidates;
    if(layout==PAL_VGA_LOCATION_CHAIN_PACKED) next.latch_address=loc.row;
    else next.latch_address=phys-(layout==PAL_VGA_LOCATION_ODD_ALIGNED?0xb8000UL:0xa0000UL);
    if(next.latch_address>=cap/4UL) return 0;
    *route=next;
    return 1;
}

int pal_vga_route_write_ready(const PAL_VgaRegisterState *r,const PAL_VgaCpuRoute *route)
{
    return route && regs_ready(r) && address_ready(&route->byte) &&
           !(r->gc[5]&3u) && !(r->gc[1]&15u) &&
           !(r->gc[3]&31u) && r->gc[8]==255u;
}

static rg_u8 rotate(rg_u8 b,unsigned n)
{
    /* unsigned shifts bounded by 7; valid on 16-bit C89. */
    if(!n) return b;
    return (rg_u8)(((unsigned)b>>n)|((unsigned)b<<(8u-n)));
}
static rg_u8 logic(rg_u8 v,rg_u8 l,unsigned op)
{
    switch(op) {
    case 1: return (rg_u8)(v&l);
    case 2: return (rg_u8)(v|l);
    case 3: return (rg_u8)(v^l);
    default: return v;
    }
}
static rg_u8 plane_byte(const PAL_VgaRegisterState *r,unsigned p,rg_u8 host,rg_u8 l)
{
    unsigned mode=r->gc[5]&3u, bit=1u<<p;
    rg_u8 data, mask=r->gc[8];
    rg_u8 rotated=rotate(host,r->gc[3]&7u);
    rg_u8 set=(r->gc[0]&bit)?255u:0u;
    if(mode==1u) return l;
    if(mode==3u) {
        mask=(rg_u8)(mask&rotated);
        data=set;
    } else {
        data=mode==2u?((host&bit)?255u:0u):
                        ((r->gc[1]&bit)?set:rotated);
    }
    /* IBM VGA defines Function Select for modes 0, 2 and 3.
     * Mode 3 differs in its mask and data source, not its ALU. */
    data=logic(data,l,(r->gc[3]>>3)&3u);
    return (rg_u8)((data&mask)|(l&(rg_u8)~mask));
}
int pal_vga_memory_effect(const PAL_VgaRegisterState *r,const PAL_VgaMemAddress *a,
                           const PAL_VgaLatchImage *l,rg_u8 host,PAL_VgaWriteEffect *e)
{
    unsigned p,bit;
    if(!e) return 0;
    memset(e,0,sizeof(*e));
    if(!regs_ready(r) || !address_ready(a)) return 0;
    e->affected=a->write_planes&r->seq[2]&15u;
    for(p=0;p<4u;++p) {
        bit=1u<<p;
        if(!(e->affected&bit)) continue;
        if(l && l->valid) {
            e->bytes[p]=plane_byte(r,p,host,l->bytes[p]);
            e->known|=bit;
        } else {
            /* Each output bit is a function of ONLY its corresponding
             * latch bit. Endpoints 00/FF cover both possibilities for
             * every bit. If equal, the whole byte is independent. */
            rg_u8 lo=plane_byte(r,p,host,0), hi=plane_byte(r,p,host,255);
            if(lo==hi) { e->bytes[p]=lo; e->known|=bit; }
        }
    }
    return 1;
}
int pal_vga_memory_observe_write(PAL_VgaScratchShadow *s,const PAL_VgaRegisterState *r,
                                 const PAL_VgaMemAddress *a,const PAL_VgaLatchImage *l,
                                 rg_u8 host)
{
    PAL_VgaWriteEffect e;
    if(!s) return 0;
    if(!pal_vga_memory_effect(r,a,l,host,&e)) {
        pal_vga_scratch_forget(s);
        return 0;
    }
    pal_vga_scratch_observe(s,a->address,e.affected,e.known,e.bytes);
    return 1;
}
int pal_vga_memory_read_value(const PAL_VgaRegisterState *r,const PAL_VgaMemAddress *a,
                               const PAL_VgaLatchImage *l,rg_u8 *out)
{
    unsigned p;
    rg_u8 value=255u;
    if(!out || !regs_ready(r) || !address_ready(a) || !l || !l->valid) return 0;
    if(!(r->gc[5]&8u)) value=l->bytes[a->read_plane];
    else for(p=0;p<4u;++p)
        if(r->gc[7]&(1u<<p)) {
            rg_u8 expect=(r->gc[2]&(1u<<p))?255u:0u;
            value=(rg_u8)(value & (rg_u8)~(l->bytes[p]^expect));
        }
    *out=value;
    return 1;
}
static int image_ready(const PAL_VgaContextImage *s,const PAL_VgaMemAddress *a)
{
    return s && s->valid && s->latches.valid && s->binding && s->store &&
           s->store->capacity==s->binding->capacity &&
           capacity_ready(s->store->capacity) &&
           regs_ready(&s->regs) && address_ready(a) &&
           a->address<s->store->capacity/4UL;
}
static int image_fault(PAL_VgaContextImage *s)
{
    s->valid=0; s->latches.valid=0;
    return 0;
}
/* A read builds the next image locally, and publishes no result
 * until every backing read has succeeded. */
static int load_latches(PAL_VgaContextImage *s,rg_offset row,PAL_VgaLatchImage *next)
{
    unsigned p;
    rg_offset size=s->store->capacity/4UL;
    next->valid=1;
    for(p=0;p<4u;++p)
        if(!s->store->read(s->store->cookie,p*size+row,next->bytes+p,1u))
            return image_fault(s);
    return 1;
}
int pal_vga_virtual_read(PAL_VgaContextImage *s,const PAL_VgaMemAddress *a,rg_u8 *out)
{
    PAL_VgaLatchImage next;
    if(!out || !image_ready(s,a) || !s->store->read) return 0;
    if(!load_latches(s,a->address,&next)) return 0;
    if(!pal_vga_memory_read_value(&s->regs,a,&next,out)) return image_fault(s);
    s->latches=next;
    return 1;
}
int pal_vga_virtual_routed_read(PAL_VgaContextImage *s,const PAL_VgaCpuRoute *route,rg_u8 *out)
{
    PAL_VgaLatchImage next;
    rg_u8 result;
    rg_offset size;
    if(!route || !out || !image_ready(s,&route->byte) || !s->store->read ||
       (s->regs.gc[5]&8u)) return 0;
    size=s->store->capacity/4UL;
    if(route->latch_address>=size) return 0;
    if(!load_latches(s,route->latch_address,&next)) return 0;
    if(route->byte.address==route->latch_address) result=next.bytes[route->byte.read_plane];
    else if(!s->store->read(s->store->cookie,route->byte.read_plane*size+
                           route->byte.address,&result,1u)) return image_fault(s);
    *out=result;
    s->latches=next;
    return 1;
}
int pal_vga_virtual_write(PAL_VgaContextImage *s,const PAL_VgaMemAddress *a,rg_u8 host)
{
    PAL_VgaWriteEffect e;
    unsigned p;
    rg_offset size;
    if(!image_ready(s,a) || !s->store->write ||
       !pal_vga_memory_effect(&s->regs,a,&s->latches,host,&e) ||
       e.affected!=e.known) return 0;
    size=s->store->capacity/4UL;
    for(p=0;p<4u;++p)
        if((e.affected&(1u<<p)) &&
           !s->store->write(s->store->cookie,p*size+a->address,e.bytes+p,1u))
            return image_fault(s);
    return 1;
}

int pal_vga_virtual_routed_write(PAL_VgaContextImage *s,const PAL_VgaCpuRoute *route,rg_u8 host)
{
    if(!s || !route || !image_ready(s,&route->byte) ||
       route->latch_address>=s->store->capacity/4UL ||
       !pal_vga_route_write_ready(&s->regs,route)) return 0;
    return pal_vga_virtual_write(s,&route->byte,host);
}
