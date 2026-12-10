/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_guest_ports.h"

int pal_vga_port_ready(const PAL_VgaRegisterState *r,const PAL_VgaAccessState *s)
{
    return r && r->valid && pal_vga_access_ready(s) &&
           (r->misc&1u)==s->color_io && r->attr_index==s->attr_index;
}
static unsigned crtc_port(const PAL_VgaRegisterState *r)
{
    return (r->misc&1u)?0x3d4u:0x3b4u;
}
static rg_u8 masked(rg_u8 old,rg_u8 value,unsigned mask)
{
    return (rg_u8)((old&~mask)|(value&mask));
}

int pal_vga_port_read(PAL_VgaRegisterState *r,PAL_VgaAccessState *s,
                      const PAL_VgaPortModel *model,unsigned port,rg_u8 *out)
{
    unsigned cp,index;
    rg_u8 value;
    if(!out || !model || !pal_vga_port_ready(r,s)) return 0;
    cp=crtc_port(r);
    if(port==cp) value=r->crtc_index;
    else if(port==cp+1u) {
        if(r->crtc_index>=25u) return 0;
        value=r->crtc[r->crtc_index];
    } else if(port==cp+6u) {
        if(!model->status || !model->status(model->cookie,r,port,&value)) return 0;
    } else switch(port) {
    case 0x3ccu: value=r->misc; break;
    case 0x3cau: value=r->feature; break;
    case 0x3c4u: value=r->seq_index; break;
    case 0x3c5u:
        if(r->seq_index>=5u) return 0;
        value=r->seq[r->seq_index]; break;
    case 0x3ceu: value=r->gc_index; break;
    case 0x3cfu:
        if(r->gc_index>=9u) return 0;
        value=r->gc[r->gc_index]; break;
    case 0x3c0u: value=s->attr_index; break;
    case 0x3c1u:
        index=s->attr_index&31u;
        if(index>=21u || (index<16u && (s->attr_index&32u))) return 0;
        value=r->attr[index]; break;
    case 0x3c6u: value=r->pel_mask; break;
    case 0x3c7u: value=s->dac_read?3u:0u; break;
    case 0x3c8u:
        /* Only the complete write-address boundary is qualified. */
        if(s->dac_read || s->dac_component) return 0;
        value=s->dac_index; break;
    case 0x3c9u:
        if(!s->dac_read) return 0;
        value=r->dac[s->dac_index][s->dac_component];
        if(value>63u) return 0;
        break;
    default: return 0;
    }
    pal_vga_access_observe(s,port,0,value);
    *out=value;
    return 1;
}

int pal_vga_port_write(PAL_VgaRegisterState *r,PAL_VgaAccessState *s,
                       const PAL_VgaPortModel *model,unsigned port,rg_u8 value)
{
    static const unsigned gc_mask[9]={15u,15u,15u,31u,3u,0x7bu,15u,15u,255u};
    static const unsigned sr_mask[5]={0u,0x20u,15u,0x3fu,14u};
    static const unsigned attr_mask[5]={0u,0x3fu,0x3fu,15u,15u};
    unsigned cp,index,mask;
    if(!model || !pal_vga_port_ready(r,s)) return 0;
    cp=crtc_port(r);
    if(port==cp) {
        if(value>=25u) return 0;
        r->crtc_index=value;
    } else if(port==cp+1u) {
        /* Only cursor and display-start addressing, NOT timing,
         * IRQ, protect control or arbitrary mode programming. */
        index=r->crtc_index;
        if(index<10u || index>15u) return 0;
        mask=index==10u?0x3fu:index==11u?0x7fu:255u;
        r->crtc[index]=masked(r->crtc[index],value,mask);
    } else switch(port) {
    case 0x3c2u:
        /* Only color/mono I/O select and RAM enable. No clock,
         * sync polarity or other timing changes. */
        if((r->misc^value)&~3u) return 0;
        r->misc=value; break;
    case 0x3c4u:
        if(value>=5u) return 0;
        r->seq_index=value; break;
    case 0x3c5u:
        index=r->seq_index;
        if(index>=5u || index==0u) return 0;
        if(index==1u && ((r->seq[index]^value)&~sr_mask[index])) return 0;
        r->seq[index]=masked(r->seq[index],value,sr_mask[index]); break;
    case 0x3ceu:
        if(value>=9u) return 0;
        r->gc_index=value; break;
    case 0x3cfu:
        index=r->gc_index;
        if(index>=9u) return 0;
        r->gc[index]=masked(r->gc[index],value,gc_mask[index]); break;
    case 0x3c0u:
        if(!s->attr_data) {
            if(value>63u || (value&31u)>=21u) return 0;
            r->attr_index=value;
        } else {
            index=s->attr_index&31u;
            if(index>=21u || index==16u ||
               (index<16u && (s->attr_index&32u))) return 0;
            mask=index<16u?63u:attr_mask[index-16u];
            r->attr[index]=masked(r->attr[index],value,mask);
        }
        break;
    case 0x3c7u: case 0x3c8u:
        /* Changing the address mid-triplet intentionally discards
         * an incomplete buffered DAC write, not immediate writes. */
        break;
    case 0x3c9u:
        if(s->dac_read || (model->dac_commit!=PAL_VGA_DAC_COMPONENT &&
                          model->dac_commit!=PAL_VGA_DAC_TRIPLET)) return 0;
        index=s->dac_index;
        if(model->dac_commit==PAL_VGA_DAC_COMPONENT)
            r->dac[index][s->dac_component]=(rg_u8)(value&63u);
        else if(s->dac_component==2u) {
            r->dac[index][0]=s->pending[0];
            r->dac[index][1]=s->pending[1];
            r->dac[index][2]=(rg_u8)(value&63u);
        }
        break;
    /* PEL mask write, feature/IRQ control, reset and extension
     * protocols deliberately out of scope. */
    default: return 0;
    }
    pal_vga_access_observe(s,port,1,value);
    return 1;
}

int pal_vga_port_write_indexed(PAL_VgaRegisterState *r,PAL_VgaAccessState *s,
                               const PAL_VgaPortModel *model,unsigned port,unsigned long word)
{
    rg_u8 *selector,old;
    if(!pal_vga_port_ready(r,s) || word>65535UL) return 0;
    if(port==0x3c4u) selector=&r->seq_index;
    else if(port==0x3ceu) selector=&r->gc_index;
    else if(port==crtc_port(r)) selector=&r->crtc_index;
    else return 0;
    old=*selector;
    if(!pal_vga_port_write(r,s,model,port,(rg_u8)word)) return 0;
    if(!pal_vga_port_write(r,s,model,port+1u,(rg_u8)(word>>8))) {
        *selector=old;
        return 0;
    }
    return 1;
}

PAL_VgaGuestResult pal_vga_guest_port_read(PAL_VgaGuestMemory *g,const PAL_VgaPortModel *model,
                                            unsigned port,rg_u8 *value)
{
    PAL_VgaGuestResult rc=pal_vga_guest_memory_check(g);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(!pal_vga_port_ready(&g->image->regs,&g->image->access))
        return pal_vga_guest_memory_fault(g);
    return pal_vga_port_read(&g->image->regs,&g->image->access,model,port,value)?
             PAL_VGA_GUEST_OK:PAL_VGA_GUEST_UNSUPPORTED;
}
PAL_VgaGuestResult pal_vga_guest_port_write(PAL_VgaGuestMemory *g,const PAL_VgaPortModel *model,
                                             unsigned port,rg_u8 value)
{
    PAL_VgaGuestResult rc=pal_vga_guest_memory_check(g);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    if(!pal_vga_port_ready(&g->image->regs,&g->image->access))
        return pal_vga_guest_memory_fault(g);
    return pal_vga_port_write(&g->image->regs,&g->image->access,model,port,value)?
             PAL_VGA_GUEST_OK:PAL_VGA_GUEST_UNSUPPORTED;
}

PAL_VgaGuestResult pal_vga_guest_port_write_indexed(PAL_VgaGuestMemory *g,
                                      const PAL_VgaPortModel *model,unsigned port,unsigned long word)
{
    PAL_VgaGuestResult rc=pal_vga_guest_memory_check(g);
    if(rc!=PAL_VGA_GUEST_OK) return rc;
    return pal_vga_port_write_indexed(&g->image->regs,&g->image->access,model,port,word)?
             PAL_VGA_GUEST_OK:PAL_VGA_GUEST_UNSUPPORTED;
}
