/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_timing.h"

/* Bound both axes to keep all frame products and phase arithmetic
 * comfortably within 32 bits on a native 16-bit C89 compiler. */
static int profile_valid(const PAL_VgaTimingProfile *p)
{
    return p && p->h_total<=8192u && p->v_total<=8192u &&
           p->h_active && p->h_active<p->h_total &&
           p->v_active && p->v_active<=p->v_retrace_start &&
           p->v_retrace_start<p->v_retrace_end &&
           p->v_retrace_end<=p->v_total;
}
static rg_offset frame_ticks(const PAL_VgaTimingProfile *p)
{
    return (rg_offset)p->h_total*p->v_total;
}
int pal_vga_timing_vga_profile(const PAL_VgaRegisterState *r,PAL_VgaTimingProfile *out)
{
    PAL_VgaTimingProfile p;
    unsigned overflow,start,width;
    if(!r || !r->valid || !out || (r->seq[0]&3u)!=3u ||
       !(r->crtc[0x17]&0x80u) || (r->crtc[0x17]&4u) ||
       (r->crtc[9]&0x80u) || (r->crtc[3]&0x60u) ||
       (r->crtc[5]&0x60u)) return 0;
    overflow=r->crtc[7];
    p.h_total=(unsigned)r->crtc[0]+5u;
    p.h_active=(unsigned)r->crtc[1]+1u;
    p.v_total=(r->crtc[6]|((overflow&1u)<<8)|((overflow&32u)<<4))+2u;
    p.v_active=(r->crtc[0x12]|((overflow&2u)<<7)|((overflow&64u)<<3))+1u;
    start=r->crtc[0x10]|((overflow&4u)<<6)|((overflow&128u)<<2);
    /* Low four bits compare against the vertical counter. Refuse
     * equal endpoints (ambiguous zero/full comparator interval)
     * and intervals crossing the frame boundary. */
    width=((unsigned)(r->crtc[0x11]&15u)+16u-(start&15u))&15u;
    p.v_retrace_start=start;
    p.v_retrace_end=start+width;
    if(!profile_valid(&p)) return 0;
    *out=p;
    return 1;
}
int pal_vga_timing_init(PAL_VgaTiming *t,const PAL_VgaRegisterState *r,
                         const PAL_VgaTimingProfile *p,rg_offset phase,PAL_VgaStatusBit7 status7)
{
    if(!t) return 0;
    t->valid=0;
    if(!r || !r->valid || (r->seq[0]&3u)!=3u || !profile_valid(p) ||
       phase>=frame_ticks(p) ||
       (status7!=PAL_VGA_STATUS7_ZERO && status7!=PAL_VGA_STATUS7_INVERSE_VR)) return 0;
    t->regs=r;
    t->profile=*p;
    t->status7=status7;
    t->phase=phase;
    t->valid=1;
    return 1;
}
void pal_vga_timing_forget(PAL_VgaTiming *t)
{
    if(t) t->valid=0;
}
static int ready(const PAL_VgaTiming *t)
{
    return t && t->valid && t->regs && t->regs->valid &&
           (t->regs->seq[0]&3u)==3u && profile_valid(&t->profile) &&
           t->phase<frame_ticks(&t->profile) &&
           (t->status7==PAL_VGA_STATUS7_ZERO || t->status7==PAL_VGA_STATUS7_INVERSE_VR);
}
int pal_vga_timing_advance(PAL_VgaTiming *t,rg_offset elapsed)
{
    rg_offset frame;
    if(!ready(t)) return 0;
    frame=frame_ticks(&t->profile);
    t->phase=(t->phase+elapsed%frame)%frame;
    return 1;
}
int pal_vga_timing_status(void *cookie,const PAL_VgaRegisterState *r,unsigned port,rg_u8 *out)
{
    const PAL_VgaTiming *t=cookie;
    unsigned x,y;
    rg_u8 value=0;
    if(!out || !ready(t) || r!=t->regs ||
       port!=((r->misc&1u)?0x3dau:0x3bau)) return 0;
    x=(unsigned)(t->phase%t->profile.h_total);
    y=(unsigned)(t->phase/t->profile.h_total);
    if(x>=t->profile.h_active || y>=t->profile.v_active) value|=1u;
    if(y>=t->profile.v_retrace_start && y<t->profile.v_retrace_end) value|=8u;
    if(t->status7==PAL_VGA_STATUS7_INVERSE_VR && !(value&8u)) value|=128u;
    *out=value;
    return 1;
}
