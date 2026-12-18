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
#define PAL_R_VERSION 0x0269u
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
