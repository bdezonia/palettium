; SPDX-License-Identifier: Apache-2.0
; System-only lab entry. The C dispatcher qualifies a full-screen
; return. Preserve the terminal diagnostic for unsupported requests.
.386p
.model flat
extrn _pal_vdd_public_dispatch_native:near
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
    pushfd
    pushad
    cld
    mov eax,esp
    push eax
    push 13
    call _pal_vdd_public_dispatch_native
    add esp,8
    cmp eax,1
    jne short update_refused
    popad
    popfd
    ret
update_refused:
    popad
    popfd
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
