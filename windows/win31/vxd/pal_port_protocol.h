#ifndef PAL_PORT_PROTOCOL_H
#define PAL_PORT_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Opt-in disposable 86Box non-video port qualification only. No port
 * number, client pointer, device command or hardware output supplied. */
#define PAL_P_PORT 0x00e9u
#define PAL_P_AX 0xe7adu
#define PAL_P_BX 0x5041u
#define PAL_P_CX 0x4c56u
#define PAL_P_DX 0x5054u
#define PAL_P_VERSION 0x0245u
#define PAL_P_DI 0xa85au
#define PAL_P_REPLY 0x5054u
#define PAL_P_SYSTEM 1u
#define PAL_P_INSTALLED 2u
#define PAL_P_READY 4u
#define PAL_P_FAULT 8u
#define PAL_P_OK 7u
#define PAL_P_READS 4u
/* Query returns flags CX, exact current guest generation DX, guest
 * read count SI, global unexpected count DI. Query has no side effects.
 * Value at read number n (one based); modulo 64, never 00/FF. */
#define PAL_P_VALUE(g,n) (0x40u+(((g)*17u+(n)*13u)&63u))
#endif
