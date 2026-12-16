#ifndef PAL_BACK_PROTOCOL_H
#define PAL_BACK_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
#define PAL_B_AX 0xe7acu
#define PAL_B_BX 0x5041u
#define PAL_B_CX 0x4c56u
#define PAL_B_DX 0x424bu
#define PAL_B_VERSION 0x0238u
#define PAL_B_BANK 0xa700u
#define PAL_B_REPLY 0x504bu
#define PAL_B_BANKS 8u
#define PAL_B_INVARIANT 1u
#define PAL_B_TAGS 2u
#define PAL_B_CURRENT_GUEST 4u
#define PAL_B_SYSTEM 8u
#define PAL_B_OVERFLOW 16u
#define PAL_B_ALL 15u
/* CX epoch, DX/SI/DI bank values:
 * 0 flags, tag writes, peak attached
 * 1 guest created, initialized, destroyed
 * 2 logical leases acquired, freed, pending
 * 3 attached count, stopped guests, normal terminations
 * 4 current generation low/high, native stage
 * 5 missed, refused, allocation failures
 * 6 probe faults, hardware attempts, tag verification passes
 * 7 last generation low/high, reserved
 * No addresses, commands, or guest-supplied pointers. */
#endif
