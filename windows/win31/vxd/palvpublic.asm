; SPDX-License-Identifier: Apache-2.0
; Ring-0 service entries. Exact input/output frame belongs to PUSHAD.
; The undocumented 0Dh remains unresolved; PM entry is independent.
.386p
.model flat
extrn _pal_vdd_public_dispatch_native:near
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_VDD_GET_VERSION_SVC
PAL_VDD_GET_VERSION_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 0
    jmp public_call
PAL_VDD_GET_VERSION_SVC endp

public PAL_VDD_PIF_STATE_SVC
PAL_VDD_PIF_STATE_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 1
    jmp public_call
PAL_VDD_PIF_STATE_SVC endp

public PAL_VDD_GET_GRAB_RTN_SVC
PAL_VDD_GET_GRAB_RTN_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 2
    jmp public_call
PAL_VDD_GET_GRAB_RTN_SVC endp

public PAL_VDD_HIDE_CURSOR_SVC
PAL_VDD_HIDE_CURSOR_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 3
    jmp public_call
PAL_VDD_HIDE_CURSOR_SVC endp

public PAL_VDD_SET_VM_TYPE_SVC
PAL_VDD_SET_VM_TYPE_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 4
    jmp public_call
PAL_VDD_SET_VM_TYPE_SVC endp

public PAL_VDD_GET_MOD_TIME_SVC
PAL_VDD_GET_MOD_TIME_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 5
    jmp public_call
PAL_VDD_GET_MOD_TIME_SVC endp

public PAL_VDD_SET_HCUR_TRACK_SVC
PAL_VDD_SET_HCUR_TRACK_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 6
    jmp public_call
PAL_VDD_SET_HCUR_TRACK_SVC endp

public PAL_VDD_MSG_CLEAR_SVC
PAL_VDD_MSG_CLEAR_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 7
    jmp public_call
PAL_VDD_MSG_CLEAR_SVC endp

public PAL_VDD_MSG_FOREGROUND_SVC
PAL_VDD_MSG_FOREGROUND_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 8
    jmp public_call
PAL_VDD_MSG_FOREGROUND_SVC endp

public PAL_VDD_MSG_BACKGROUND_SVC
PAL_VDD_MSG_BACKGROUND_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 9
    jmp public_call
PAL_VDD_MSG_BACKGROUND_SVC endp

public PAL_VDD_MSG_TEXT_SVC
PAL_VDD_MSG_TEXT_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 10
    jmp public_call
PAL_VDD_MSG_TEXT_SVC endp

public PAL_VDD_MSG_CURSOR_SVC
PAL_VDD_MSG_CURSOR_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 11
    jmp public_call
PAL_VDD_MSG_CURSOR_SVC endp

public PAL_VDD_QUERY_ACCESS_SVC
PAL_VDD_QUERY_ACCESS_SVC proc near
    pushfd
    pushad
    mov eax,esp
    push eax
    push 12
    jmp public_call
PAL_VDD_QUERY_ACCESS_SVC endp

public_call:
    cld
    call _pal_vdd_public_dispatch_native
    add esp,8
    cmp eax,1
    jne short public_fatal
    popad
    popfd
    ret
public_fatal:
    popad
    popfd
    cld
    xor eax,eax
    xor esi,esi
public_stop:
    int 20h
    dd 000100beh
    jmp short public_stop
; A grab registration returns this resident callback in ESI.
; Shell later calls it near with EBX = VM handle, no return value.
; The system-only lab has no VMDA/DOS capture consumer. Unsupported
; grabs are expressly allowed to do nothing: never read EBX, touch
; hardware, allocate memory, signal an event or claim a captured image.
; Preserve all registers/flags even though the ABI permits clobbers.
public PAL_VDD_LAB_GRAB_UNAVAILABLE
PAL_VDD_LAB_GRAB_UNAVAILABLE proc near
    ret
PAL_VDD_LAB_GRAB_UNAVAILABLE endp

; Separate cdecl address getter with an auditable loader relocation.
public _pal_vdd_lab_grab_address
_pal_vdd_lab_grab_address proc near
    mov eax,offset flat:PAL_VDD_LAB_GRAB_UNAVAILABLE
    ret
_pal_vdd_lab_grab_address endp
_LTEXT ends
end
