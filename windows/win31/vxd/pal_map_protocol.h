#ifndef PAL_MAP_PROTOCOL_H
#define PAL_MAP_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
#define PAL_M_AX 0xe7aeu
#define PAL_M_BX 0x5041u
#define PAL_M_CX 0x4c56u
#define PAL_M_DX 0x4d50u
#define PAL_M_VERSION 0x0246u
#define PAL_M_DI 0xa85bu
#define PAL_M_REPLY 0x4d50u
#define PAL_M_RESERVED 1u
#define PAL_M_SYSTEM_NUL 2u
#define PAL_M_LIVE 4u
#define PAL_M_FAULT 8u
#define PAL_M_OK 7u
#define PAL_M_MIN_SEG 0x1000u
#define PAL_M_MAX_SEG 0x9f00u
#define PAL_M_BYTES 4096u
#define PAL_M_VALUE(g,i) (0x40u+(((g)*17u+(i)*13u)&63u))
#endif
