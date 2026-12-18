#ifndef RG_V86_BYTE_H
#define RG_V86_BYTE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rgfx.h"

/* Normalized 386+ V86 state, NOT a native client-stack layout.
 * GPR and segment indices follow x86 encodings; all values are
 * unsigned, 32-bit registers and 16-bit selectors. */
enum { RG_V86_AX,RG_V86_CX,RG_V86_DX,RG_V86_BX,
       RG_V86_SP,RG_V86_BP,RG_V86_SI,RG_V86_DI };
enum { RG_V86_ES,RG_V86_CS,RG_V86_SS,RG_V86_DS,RG_V86_FS,RG_V86_GS };
typedef struct RG_V86Frame {
    unsigned long gpr[8],ip,flags;
    unsigned seg[6];
} RG_V86Frame;

/* Fetch one byte of stable, proven instruction RAM from THIS frame's
 * VM. No MMIO, VGA, allocation, scheduling, mutation or reentry.
 * Failure must leave output untouched. Caller proves current V86
 * restart state, address aliases, instruction fetch permissions,
 * no debug/watchpoint or interrupt-shadow semantics to reproduce. */
typedef int (*RG_V86Fetch)(void *,rg_offset,rg_u8 *);
typedef struct RG_V86Byte {
    rg_offset address;
    unsigned length,writing,reg;
    rg_u8 value;   /* write operand; filled by memory operation for read */
} RG_V86Byte;
typedef enum RG_V86Decode {
    RG_V86_DECODE_OK=0,RG_V86_DECODE_FRAME,RG_V86_DECODE_FETCH,
    RG_V86_DECODE_UNSUPPORTED
} RG_V86Decode;

/* Only single byte MOV, default 16-bit operands/addresses, optional
 * single segment override; no A20-sensitive address or IP wrap.
 * On failure leaves request untouched. Decode does not touch data. */
RG_V86Decode rg_v86_byte_decode(const RG_V86Frame *,RG_V86Fetch,void *,
                              RG_V86Byte *);
/* Infallible commit of a successful, unchanged decoded request with
 * the read value (ignored for writes). ONLY after one successful
 * memory event; frame must still match the exact decode snapshot.
 * Caller must be able to publish this normalized frame without
 * failure before resuming, or take terminal disposition. */
void rg_v86_byte_retire(RG_V86Frame *,const RG_V86Byte *,rg_u8);
#endif
