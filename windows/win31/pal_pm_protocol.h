#ifndef PAL_WIN31_PM_PROTOCOL_H
#define PAL_WIN31_PM_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Private cooperating DRV/VDD protocol. Not a standard VDD API.
 * Six 16-bit register words, NO client addresses, VM IDs or flags.
 * Magic/version identify the protocol, not a trusted caller.
 * Request AX/BX/CX = magic/tag/version, DX command, SI:DI token
 * (SI low, DI high). Response AX changes, BX/CX identify protocol,
 * DX status, SI/DI result token. On successful ENTER ONLY, CX is
 * the private LDT window selector instead of version. HELLO checks
 * version 2 and never delivers a selector. No CF dependency. */
#define PAL_PM_REQUEST 0xe7afu
#define PAL_PM_REPLY 0x5052u
#define PAL_PM_TAG 0x504du
#define PAL_PM_VERSION 2u
#define PAL_PM_HELLO 1u
#define PAL_PM_ENTER 2u
#define PAL_PM_LEAVE 3u
#define PAL_PM_OK 1u
#define PAL_PM_BUSY 2u
#define PAL_PM_DENIED 3u
#define PAL_PM_BAD 4u
#define PAL_PM_FAULT 5u
typedef struct PAL_PmWords {
    unsigned short ax,bx,cx,dx,si,di;
} PAL_PmWords;
#endif
