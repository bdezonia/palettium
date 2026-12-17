#ifndef PAL_VGA_RESOURCE_PORTS_H
#define PAL_VGA_RESOURCE_PORTS_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Candidate legacy display port inventory shared by platform adapters.
 * Only specific conventional VGA ports; do NOT claim entire 3Bx/3Dx
 * ranges (notably 3BC/3BD/3BE may belong to a parallel port).
 * This inventory is not a hardware detection or decode-coverage proof.
 * Board/bus/alias/setup-port qualification is still required.
 */
#define PAL_VGA_RESOURCE_PORT_MAX 64u
typedef struct PAL_VgaResourcePorts {
    unsigned count;
    unsigned port[PAL_VGA_RESOURCE_PORT_MAX];
} PAL_VgaResourcePorts;

int pal_vga_resource_port_add(PAL_VgaResourcePorts *,unsigned);
int pal_vga_resource_ports_valid(const PAL_VgaResourcePorts *);
int pal_vga_resource_ports_contains(const PAL_VgaResourcePorts *,unsigned);
int pal_vga_resource_ports_base(PAL_VgaResourcePorts *);
int pal_vga_resource_ports_complete_base(const PAL_VgaResourcePorts *);
#endif
