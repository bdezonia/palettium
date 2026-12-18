/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_bus.h"

static int fail(PAL_Win31VddBus *b)
{
    if(b && b->phase!=PAL_VDD_BUS_CLOSED) b->phase=PAL_VDD_BUS_FAULT;
    return 0;
}
static int registered(const PAL_Win31VddBus *b)
{
    return b && b->control && pal_win31_vdd_native_registered(b->control->native);
}
static int active(PAL_Win31VddBus *b)
{
    const PAL_Win31VddFence *f;
    if(!b || b->phase!=PAL_VDD_BUS_ACTIVE) return 0;
    f=b->fence;
    if(!registered(b) || !f || f->control!=b->control || !f->scope ||
       (b->control->stage!=PAL_VDD_START_SYSTEM_INIT &&
        b->control->stage!=PAL_VDD_START_SYSTEM) ||
       !f->scope(f->scope_cookie,b->current) ||
       pal_vdd_sched_reentry() || pal_vdd_sched_current()!=b->current ||
       !rg_video_producer_drained(f->producer,f->registry))
        return fail(b);
    return 1;
}
static int port_ok(PAL_Win31VddBus *b,unsigned port)
{
    if(!active(b)) return 0;
    if(!pal_vga_resource_ports_contains(&b->control->native->resources.ports,port))
        return fail(b);
    return 1;
}
static rg_u8 read_port(void *cookie,unsigned port)
{
    PAL_Win31VddBus *b=(PAL_Win31VddBus *)cookie;
    if(!port_ok(b,port)) return 0xffu;
    return (rg_u8)pal_vdd_os_in8(port);
}
static void write_port(void *cookie,unsigned port,rg_u8 byte)
{
    PAL_Win31VddBus *b=(PAL_Win31VddBus *)cookie;
    if(port_ok(b,port)) pal_vdd_os_out8(port,byte);
}
static int range_ok(PAL_Win31VddBus *b,unsigned off,const rg_u8 *buf,unsigned n)
{
    if(!active(b)) return 0;
    if(!buf || !n || n>65535UL || off>=65536UL ||
       (unsigned long)n>65536UL-(unsigned long)off) return fail(b);
    return 1;
}
static int read_mem(void *cookie,unsigned off,rg_u8 *buf,unsigned n)
{
    PAL_Win31VddBus *b=(PAL_Win31VddBus *)cookie;
    if(!range_ok(b,off,buf,n)) return 0;
    pal_vdd_os_read8s(b->linear+off,buf,n);
    return active(b);
}
static int write_mem(void *cookie,unsigned off,const rg_u8 *buf,unsigned n)
{
    PAL_Win31VddBus *b=(PAL_Win31VddBus *)cookie;
    if(!range_ok(b,off,buf,n)) return 0;
    pal_vdd_os_write8s(b->linear+off,buf,n);
    return active(b);
}
/* Pure transport capability, not a grant. B000-B7FF is not a
 * qualified layout. The actual transfer rechecks the active scope. */
static int byte_ready(void *cookie,rg_offset physical,unsigned writing)
{
    PAL_Win31VddBus *b=cookie;
    return b && (b->phase==PAL_VDD_BUS_IDLE || b->phase==PAL_VDD_BUS_ACTIVE) &&
           writing<=1u && ((b->linear && physical>=0xa0000UL && physical<0xb0000UL) ||
                          (b->linear_b800 && physical>=0xb8000UL && physical<0xc0000UL));
}
static int live_byte(void *cookie,rg_offset physical,unsigned writing,rg_u8 *data)
{
    PAL_Win31VddBus *b=cookie;
    unsigned long at;
    if(!active(b) || !data || !byte_ready(b,physical,writing)) return fail(b);
    at=physical<0xb0000UL?b->linear+(physical-0xa0000UL):
                         b->linear_b800+(physical-0xb8000UL);
    if(writing) pal_vdd_os_write8s(at,data,1u);
    else pal_vdd_os_read8s(at,data,1u);
    return active(b);
}
int pal_win31_vdd_bus_init(PAL_Win31VddBus *b,const PAL_Win31VddControlContext *c)
{
    unsigned long linear,text;
    if(!b || b->phase!=PAL_VDD_BUS_EMPTY) return 0;
    if(!c || c->stage!=PAL_VDD_START_HOOKED || !c->busy ||
       !pal_win31_vdd_native_registered(c->native) ||
       pal_vdd_sched_current()!=c->native->system || pal_vdd_sched_reentry())
        return 0;
    b->control=c;
    linear=pal_vdd_os_map_resident_a000();
    /* Stable separate ring-0 linear mapping, not the current VM low
     * 0..10FFFFh alias. Require page alignment and no wrap. */
    if(linear<0x110000UL || linear>0xffff0000UL || (linear&4095UL))
        return fail(b);
    b->linear=linear;
    text=pal_vdd_os_map_resident_b800();
    /* A missing optional text window leaves A000 usable. A returned
     * address must be aligned, nonwrapping and disjoint from A000;
     * never use a low VM alias or overlap as renderer storage. */
    if(text && text!=0xffffffffUL) {
        if(text<0x110000UL || text>0xffff8000UL || (text&4095UL) ||
           (text>=linear?text-linear<65536UL:linear-text<32768UL))
            return fail(b);
        b->linear_b800=text;
    }
    b->live.planes=&b->io; b->live.cookie=b;
    b->live.ready=byte_ready; b->live.byte=live_byte;
    b->io.ports.cookie=b;
    b->io.ports.in_port=read_port; b->io.ports.out_port=write_port;
    b->io.read=read_mem; b->io.write=write_mem;
    b->phase=PAL_VDD_BUS_IDLE;
    return 1;
}
int pal_win31_vdd_bus_begin(PAL_Win31VddBus *b,const PAL_Win31VddFence *f)
{
    PAL_VddFenceReport report;
    if(!b || b->phase!=PAL_VDD_BUS_IDLE) return 0;
    if(!registered(b) || !f || f->control!=b->control ||
       (b->fence && b->fence!=f)) return fail(b);
    if(pal_win31_vdd_audit_v86(f,&report)!=PAL_VDD_FENCE_V86_CLOSED)
        return fail(b);
    b->fence=f; b->current=report.current;
    b->phase=PAL_VDD_BUS_ACTIVE;
    return active(b);
}
int pal_win31_vdd_bus_end(PAL_Win31VddBus *b,int completed)
{
    PAL_VddFenceReport report;
    if(!active(b) || !completed ||
       pal_win31_vdd_audit_v86(b->fence,&report)!=PAL_VDD_FENCE_V86_CLOSED ||
       report.current!=b->current) return fail(b);
    b->phase=PAL_VDD_BUS_IDLE; b->current=0;
    return 1;
}
void pal_win31_vdd_bus_close(PAL_Win31VddBus *b)
{
    if(b) { b->phase=PAL_VDD_BUS_CLOSED; b->current=0; }
}
