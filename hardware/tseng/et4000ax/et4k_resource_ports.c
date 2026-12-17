/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_resource_ports.h"
int pal_et4k_resource_ports(PAL_VgaResourcePorts *p)
{
    return pal_vga_resource_ports_base(p) &&
           pal_vga_resource_port_add(p,0x3cdu) &&
           pal_vga_resource_port_add(p,0x3bfu) &&
           pal_vga_resource_port_add(p,0x3b8u) &&
           pal_vga_resource_port_add(p,0x3d8u);
}
