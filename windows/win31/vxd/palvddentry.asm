; SPDX-License-Identifier: Apache-2.0
; Staged Win386 VDD DDB/service layout and resident native entry bridges.
; No installable image yet. Thirteen ring-0 service thunks are in
; palvpublic.asm. PM uses the actual client frame, not PUSHAD.
; No V86 API advertised: no qualified V86 API contract.
; Init order 28000000h is candidate (see v0249 docs), not qualified.
.386p
.model flat
extrn _pal_vdd_control_dispatch_native:near
extrn _pal_vdd_page_resolve_native:near
extrn _pal_vdd_io_dispatch_native:near
extrn _pal_vdd_pm_dispatch_native:near
extrn PAL_VDD_GET_VERSION_SVC:near
extrn PAL_VDD_PIF_STATE_SVC:near
extrn PAL_VDD_GET_GRAB_RTN_SVC:near
extrn PAL_VDD_HIDE_CURSOR_SVC:near
extrn PAL_VDD_SET_VM_TYPE_SVC:near
extrn PAL_VDD_GET_MOD_TIME_SVC:near
extrn PAL_VDD_SET_HCUR_TRACK_SVC:near
extrn PAL_VDD_MSG_CLEAR_SVC:near
extrn PAL_VDD_MSG_FOREGROUND_SVC:near
extrn PAL_VDD_MSG_BACKGROUND_SVC:near
extrn PAL_VDD_MSG_TEXT_SVC:near
extrn PAL_VDD_MSG_CURSOR_SVC:near
extrn PAL_VDD_QUERY_ACCESS_SVC:near
extrn PAL_VDD_CHECK_UPDATE_SOON_SVC:near

_LDATA segment dword public use32 'DATA'
public VDD_DDB
public PAL_VDD_SERVICES
VDD_DDB label byte
    dd 0
    dw 030ah
    dw 000ah
    db 1,0
    dw 0
    db 'VDD     '
    dd 28000000h
    dd offset flat:PAL_VDD_CONTROL
    dd 0
    dd offset flat:PAL_VDD_PM_API
    dd 0,0,0
    dd offset flat:PAL_VDD_SERVICES
    dd 14
PAL_VDD_SERVICES label dword
    dd offset flat:PAL_VDD_GET_VERSION_SVC
    dd offset flat:PAL_VDD_PIF_STATE_SVC
    dd offset flat:PAL_VDD_GET_GRAB_RTN_SVC
    dd offset flat:PAL_VDD_HIDE_CURSOR_SVC
    dd offset flat:PAL_VDD_SET_VM_TYPE_SVC
    dd offset flat:PAL_VDD_GET_MOD_TIME_SVC
    dd offset flat:PAL_VDD_SET_HCUR_TRACK_SVC
    dd offset flat:PAL_VDD_MSG_CLEAR_SVC
    dd offset flat:PAL_VDD_MSG_FOREGROUND_SVC
    dd offset flat:PAL_VDD_MSG_BACKGROUND_SVC
    dd offset flat:PAL_VDD_MSG_TEXT_SVC
    dd offset flat:PAL_VDD_MSG_CURSOR_SVC
    dd offset flat:PAL_VDD_QUERY_ACCESS_SVC
    dd offset flat:PAL_VDD_CHECK_UPDATE_SOON_SVC
_LDATA ends

_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_VDD_CONTROL
public PAL_VDD_PAGE_FAULT
public PAL_VDD_IO_TRAP
public PAL_VDD_PM_API
PAL_VDD_CONTROL proc near
    pushfd
    pushad
    cld
    mov eax,esp
    push eax
    call _pal_vdd_control_dispatch_native
    add esp,4
    test eax,eax
    jz short ctl_ok
    cmp eax,1
    je short ctl_veto
    jmp short callback_fatal
ctl_ok:
    popad
    popfd
    clc
    ret
ctl_veto:
    popad
    popfd
    stc
    ret
PAL_VDD_CONTROL endp

; EAX=page number, EBX=actual VM. No CR2 or guest EBP assumption.
PAL_VDD_PAGE_FAULT proc near
    pushfd
    pushad
    cld
    push ebx
    push eax
    call _pal_vdd_page_resolve_native
    add esp,8
    cmp eax,1
    jne short callback_fatal
    popad
    popfd
    ret
PAL_VDD_PAGE_FAULT endp

; EAX=OUT data / IN result, EBX=VM, ECX=IOType, EDX=port.
; Pointer to saved EAX is private bridge storage; EBP never dereferenced.
PAL_VDD_IO_TRAP proc near
    pushfd
    pushad
    cld
    lea eax,[esp+28]
    push edx
    push ecx
    push ebx
    push eax
    call _pal_vdd_io_dispatch_native
    add esp,16
    cmp eax,1
    jne short callback_fatal
    popad
    popfd
    ret
PAL_VDD_IO_TRAP endp

; Protected-mode API EBX=VM, EBP=client register structure.
; Client reply is written only by the checked C frame gateway.
; Never use POPAD data or host EFLAGS as the client reply.
PAL_VDD_PM_API proc near
    pushfd
    pushad
    cld
    push ebp
    push ebx
    call _pal_vdd_pm_dispatch_native
    add esp,8
    cmp eax,1
    jne short callback_fatal
    popad
    popfd
    ret
PAL_VDD_PM_API endp

; Fatal_Error_Handler (VMM 00BEh) is documented non-returning.
; No path from a refused/unfinished callback to VMM's normal retry
; or I/O completion. This whole-session fatal path is bring-up only;
; future native per-VM stop/fence policy must be separately verified.
callback_fatal:
    popad
    popfd
    cld
    xor eax,eax
    xor esi,esi
fatal_stop:
    int 20h
    dd 000100beh
    jmp short fatal_stop
_LTEXT ends
end
