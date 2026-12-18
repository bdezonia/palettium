#ifndef PAL_WIN31_VDD_ABI_H
#define PAL_WIN31_VDD_ABI_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Public Windows 3.1 VDD service ordinals, corroborated by RBIL and
 * Thielen/Woodruff (see v0247 docs). The v0278 resident table
 * and thirteen documented service bridges use these exact ordinals.
 * The numbers alone do not establish service/API readiness; never
 * assemble a fake complete replacement from missing implementations. */
#define PAL_VDD_DEVICE_ID 0x000au
typedef enum PAL_Win31VddService {
    PAL_VDD_GET_VERSION=0x00,
    PAL_VDD_PIF_STATE=0x01,
    PAL_VDD_GET_GRAB_RTN=0x02,
    PAL_VDD_HIDE_CURSOR=0x03,
    PAL_VDD_SET_VM_TYPE=0x04,
    PAL_VDD_GET_MOD_TIME=0x05,
    PAL_VDD_SET_HCUR_TRACK=0x06,
    PAL_VDD_MSG_CLEAR=0x07,
    PAL_VDD_MSG_FOREGROUND=0x08,
    PAL_VDD_MSG_BACKGROUND=0x09,
    PAL_VDD_MSG_TEXT=0x0a,
    PAL_VDD_MSG_CURSOR=0x0b,
    PAL_VDD_QUERY_ACCESS=0x0c,
    PAL_VDD_CHECK_UPDATE_SOON=0x0d,
    PAL_VDD_SERVICE_COUNT=0x0e
} PAL_Win31VddService;
#endif
