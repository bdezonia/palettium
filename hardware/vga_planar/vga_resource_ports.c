/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_resource_ports.h"
#include <limits.h>
/* Explicit conventional register addresses. No CRTC alias guesses,
 * LPT, legacy CGA compatibility ports, or bus setup-port assumptions. */
static const unsigned base[] = {
    0x3b4u,0x3b5u,0x3bau,
    0x3c0u,0x3c1u,0x3c2u,0x3c3u,0x3c4u,0x3c5u,
    0x3c6u,0x3c7u,0x3c8u,0x3c9u,0x3cau,0x3ccu,0x3ceu,0x3cfu,
    0x3d4u,0x3d5u,0x3dau
};
#define BASE_COUNT ((unsigned)(sizeof(base)/sizeof(base[0])))
int pal_vga_resource_ports_valid(const PAL_VgaResourcePorts *p)
{
    unsigned i;
    if(!p || !p->count || p->count>PAL_VGA_RESOURCE_PORT_MAX) return 0;
    for(i=0;i<p->count;++i) {
#if UINT_MAX > 65535u
        if(p->port[i]>65535u) return 0;
#endif
        if(i && p->port[i]<=p->port[i-1]) return 0;
    }
    return 1;
}
int pal_vga_resource_ports_contains(const PAL_VgaResourcePorts *p,unsigned port)
{
    unsigned i;
    if(!pal_vga_resource_ports_valid(p)) return 0;
    for(i=0;i<p->count;++i) if(p->port[i]==port) return 1;
    return 0;
}
int pal_vga_resource_port_add(PAL_VgaResourcePorts *p,unsigned port)
{
    unsigned i,j;
    if(!p || p->count>=PAL_VGA_RESOURCE_PORT_MAX ||
       (p->count && !pal_vga_resource_ports_valid(p))) return 0;
#if UINT_MAX > 65535u
    if(port>65535u) return 0;
#endif
    for(i=0;i<p->count && p->port[i]<port;++i) {}
    if(i<p->count && p->port[i]==port) return 0;
    for(j=p->count;j>i;--j) p->port[j]=p->port[j-1];
    p->port[i]=port; ++p->count;
    return 1;
}
int pal_vga_resource_ports_base(PAL_VgaResourcePorts *p)
{
    unsigned i;
    if(!p) return 0;
    p->count=BASE_COUNT;
    for(i=0;i<BASE_COUNT;++i) p->port[i]=base[i];
    for(;i<PAL_VGA_RESOURCE_PORT_MAX;++i) p->port[i]=0;
    return 1;
}
int pal_vga_resource_ports_complete_base(const PAL_VgaResourcePorts *p)
{
    unsigned i;
    if(!pal_vga_resource_ports_valid(p)) return 0;
    for(i=0;i<BASE_COUNT;++i) if(!pal_vga_resource_ports_contains(p,base[i])) return 0;
    return 1;
}
