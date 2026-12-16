#ifndef PAL_MEM_PROTOCOL_H
#define PAL_MEM_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Separate read-only V86 report. No supplied addresses, sizes or actions. */
#define PAL_M_AX 0xe7abu
#define PAL_M_BX 0x5041u
#define PAL_M_CX 0x4c56u
#define PAL_M_DX 0x4d45u
#define PAL_M_VERSION 0x0237u
#define PAL_M_BANK 0xa600u
#define PAL_M_REPLY 0x504du
#define PAL_M_BANKS 5u
#define PAL_M_NOT_RUN 0u
#define PAL_M_RUNNING 1u
#define PAL_M_PASS 2u
#define PAL_M_FAIL 3u
#define PAL_M_INFO 1u
#define PAL_M_ZERO 2u
#define PAL_M_BOUNDS 4u
#define PAL_M_PATTERN 8u
#define PAL_M_ALL 15u
#define PAL_M_BYTES 1310720UL
/* Bank 0: status, check mask, runs.
 * Bank 1: acquired, freed, pending leases.
 * Bank 2: observed pages A/B, first failure code.
 * Bank 3: failed block (1/2, 0 if global), offset low/high.
 * Bank 4: verified pattern bytes low/high, reserved zero.
 * Report is immutable after Init_Complete until System_Exit. */
enum PAL_M_Error {
    PAL_M_NONE=0, PAL_M_ALLOC, PAL_M_SIZE, PAL_M_ALIAS,
    PAL_M_NOT_ZERO, PAL_M_RANGE, PAL_M_WRITE, PAL_M_READ,
    PAL_M_MISMATCH, PAL_M_FREE
};
#endif
