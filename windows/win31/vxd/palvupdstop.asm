; SPDX-License-Identifier: Apache-2.0
; Explicit LAB-only failure for unqualified Windows 3.1 ordinal 0Dh.
; No normal service return. Do not include in a supported VDD.
.386p
.model flat
extrn _pal_vdd_lab_update_stop:near
_LDATA segment dword public use32 'DATA'
PAL_VDD_UPDATE_MESSAGE label byte
    db 'Palettium lab: VDD Check_Update_Soon is unsupported'
    db 0
_LDATA ends
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_VDD_CHECK_UPDATE_SOON_SVC
PAL_VDD_CHECK_UPDATE_SOON_SVC proc near
    cld
    call _pal_vdd_lab_update_stop
    xor eax,eax
    mov esi,offset flat:PAL_VDD_UPDATE_MESSAGE
update_stop:
    int 20h
    dd 000100beh
    jmp short update_stop
PAL_VDD_CHECK_UPDATE_SOON_SVC endp
_LTEXT ends
end
