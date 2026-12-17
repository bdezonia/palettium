#ifndef PAL_ET4K_RESOURCE_PORTS_H
#define PAL_ET4K_RESOURCE_PORTS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_resource_ports.h"
/* Extend the conventional VGA inventory with ET4000AX's explicit
 * bank and KEY/mode-control addresses. Candidate only, not every
 * hardware decode path. Unsupported guest access must still trap. */
int pal_et4k_resource_ports(PAL_VgaResourcePorts *);
#endif
