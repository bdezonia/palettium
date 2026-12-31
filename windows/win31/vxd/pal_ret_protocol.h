#ifndef PAL_RET_PROTOCOL_H
#define PAL_RET_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
#define PAL_R_AX 0xe7afu
#define PAL_R_BX 0x5041u
#define PAL_R_CX 0x4c56u
#define PAL_R_QUERY 0x5254u
#define PAL_R_ARM 0x4152u
#define PAL_R_FINISH 0x464eu
#define PAL_R_FLAGS 0x464cu
#define PAL_R_DIAG 0x4447u
#define PAL_R_CLAIMS 0x434cu
#define PAL_R_EARLY 0x4541u
#define PAL_R_AINFO 0x4149u
#define PAL_R_AADDR 0x4144u
#define PAL_R_CINFO 0x4349u
#define PAL_R_CADDR 0x4341u
#define PAL_R_CPTE 0x4350u
#define PAL_R_CCODE 0x4343u
/* Preflight result and observed facts; no value is authoritative
 * unless its corresponding successful-query bit is set. */
enum {
    PAL_R_PF_PENDING=0, PAL_R_PF_OK, PAL_R_PF_CONTEXT,
    PAL_R_PF_GLOBAL_QUERY, PAL_R_PF_GLOBAL_CLAIM,
    PAL_R_PF_SYSTEM_QUERY, PAL_R_PF_SYSTEM_CLAIM,
    PAL_R_PF_PTE_QUERY, PAL_R_PF_PTE_WRITABLE,
    PAL_R_PF_PTE_FOREIGN, PAL_R_PF_ASSIGN_REFUSED,
    PAL_R_PF_EARLY_MISSING, PAL_R_PF_LATE_GLOBAL_LOST,
    PAL_R_PF_LATE_SYSTEM_LOST, PAL_R_PF_GUEST_CLAIM
};
#define PAL_R_OB_CRITICAL 0x0001u
#define PAL_R_OB_DEVICE 0x0002u
#define PAL_R_OB_HANDLE 0x0004u
#define PAL_R_OB_CURRENT 0x0008u
#define PAL_R_OB_GLOBAL 0x0010u
#define PAL_R_OB_SYSTEM 0x0020u
#define PAL_R_OB_PTE 0x0040u
#define PAL_R_OB_ASSIGNED 0x0080u
#define PAL_R_OB_READBACK 0x0100u
#define PAL_R_OB_HOOKED 0x0200u
#define PAL_R_OB_EARLY_QUERY 0x0400u
#define PAL_R_OB_EARLY_POSTQUERY 0x0800u
#define PAL_R_OB_GUEST 0x1000u
/* Backing admission and native client acquisition. These record
 * the exact first failing predicate; they do not grant access. */
enum {
    PAL_R_AL_PENDING=0, PAL_R_AL_OK, PAL_R_AL_NO_HANDLE,
    PAL_R_AL_NUL_HANDLE, PAL_R_AL_NO_ADDRESS, PAL_R_AL_COUNT,
    PAL_R_AL_ADDRESS_MISMATCH, PAL_R_AL_LINEAR, PAL_R_AL_PTE_QUERY,
    PAL_R_AL_PTE_ACCESS, PAL_R_AL_PFN
};
enum {
    PAL_R_CL_PENDING=0, PAL_R_CL_OK, PAL_R_CL_CONTEXT,
    PAL_R_CL_HIGH, PAL_R_CL_ADDRESS, PAL_R_CL_CALLBACK,
    PAL_R_CL_CHANGED, PAL_R_CL_FIRST_PTE, PAL_R_CL_LAST_PTE,
    PAL_R_CL_CS, PAL_R_CL_FLAGS
};
enum {
    PAL_R_AS_PENDING=0, PAL_R_AS_CLIENT, PAL_R_AS_CODE_RANGE,
    PAL_R_AS_CODE_ALIAS, PAL_R_AS_CODE_PFN, PAL_R_AS_CODE_BYTES,
    PAL_R_AS_GUEST, PAL_R_AS_MAPPING, PAL_R_AS_CLOSURE, PAL_R_AS_ARMED
};
/* Two query pairs per sample, ARM/write/read/FINISH. */
#define PAL_R_CONTEXT 0x5800u
#define PAL_R_VERSION 0x0347u
#define PAL_R_DIRECT 0x5840u
#define PAL_R_CHECK 0x5841u
#define PAL_R_END 0x5842u
#define PAL_R_WAIT 7u
#define PAL_R_OPEN 8u
#define PAL_R_DONE 9u
#define PAL_R_RETRY 10u
#define PAL_R_PATTERN(i,n) (((i)*37u+((i)>>8)+((n)==1u?0x31u:0x97u))&255u)
#define PAL_R_DI 0xa96du
#define PAL_R_REPLY 0x5254u
#define PAL_R_PAGE 0xd0UL
#define PAL_R_LINEAR 0xd0000UL
#define PAL_R_SEG 0xd000u
#define PAL_R_OFFSET 0x21u
#define PAL_R_READY 1u
#define PAL_R_ARMED 2u
#define PAL_R_PASS 3u
#define PAL_R_REFUSED 4u
#define PAL_R_UNAVAILABLE 5u
#define PAL_R_PREPARED 6u
#define PAL_R_EXPECT_AX 0x5a7bu
#define PAL_R_EXPECT_DX 0x1236u
#define PAL_R_CODE_LEN 13u
#endif
