/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_WIRE_H
#define PAL_GRAB_WIRE_H
/* Private matched lab only. Never send to a stock VDD. */
/* Query with EBX=0, ESI=2 and all other arguments zero. */
#define PAL_GRAB_CHOOSE 1UL
#define PAL_GRAB_LITERAL 0x10000UL
#define PAL_GRAB_IDENTIFY 2u
#define PAL_GRAB_PROVIDER 0x50414c47UL
#define PAL_GRAB_REVISION 0x00010002UL
#define PAL_PM_GRAB_QUERY 0x50470101UL
#define PAL_PM_GRAB_READ  0x50470102UL
#define PAL_PM_GRAB_MAP0  0x50470103UL
#define PAL_PM_GRAB_MAP1  0x50470104UL
#define PAL_GRAB_MAP_BITS 192u
#define PAL_PM_GRAB_REPLY 0x50470100UL
#define PAL_GRAB_BLOCK 24u
#define PAL_GRAB_BYTES 8889u
#endif
