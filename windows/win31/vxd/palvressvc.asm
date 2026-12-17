; SPDX-License-Identifier: Apache-2.0
; Compile-only 32-bit Win3.1 VDD resource primitives.
; No DDB, no entry point driver, no dummy page or port handler.
; These two unresolved resident symbols must come from the real VDD.
.386p
.model flat
extrn PAL_VDD_PAGE_FAULT:near
extrn PAL_VDD_IO_TRAP:near

_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_vdd_os_version
public _pal_vdd_os_system
public _pal_vdd_os_query
public _pal_vdd_os_assign
public _pal_vdd_os_hook_page
public _pal_vdd_os_install_port
public _pal_vdd_os_enable_global

_pal_vdd_os_version proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010000h              ; Get_VMM_Version
    movzx eax,ax
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_version endp

_pal_vdd_os_system proc near
    pushfd
    pushad
    cld
    int 20h
    dd 00010003h              ; Get_Sys_VM_Handle
    mov [esp+28],ebx
    popad
    popfd
    ret
_pal_vdd_os_system endp

_pal_vdd_os_query proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]          ; hVM (0 global)
    mov ecx,[esp+44]          ; nine DWORD private buffer
    push 0                    ; flags
    push ecx
    push eax
    int 20h
    dd 00010074h              ; _Get_Device_V86_Pages_Array
    add esp,12
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_query endp

; Only scope this VDD requires. No arbitrary range, per-VM assignment,
; deassignment, physical mapping, or reclaim side effect.
_pal_vdd_os_assign proc near
    pushfd
    pushad
    cld
    push 0                    ; flags
    push 0                    ; global
    push 32                   ; complete 128KiB
    push 0a0h                 ; first PAGE number
    int 20h
    dd 00010072h              ; _Assign_Device_V86_Pages
    add esp,16
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_assign endp

_pal_vdd_os_hook_page proc near
    pushfd
    pushad
    cld
    mov eax,[esp+40]
    mov esi,offset flat:PAL_VDD_PAGE_FAULT
    int 20h
    dd 00010071h              ; Hook_V86_Page
    setnc al
    movzx eax,al
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_hook_page endp

_pal_vdd_os_install_port proc near
    pushfd
    pushad
    cld
    mov edx,[esp+40]
    mov esi,offset flat:PAL_VDD_IO_TRAP
    int 20h
    dd 00010096h              ; Install_IO_Handler
    setnc al
    movzx eax,al
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_vdd_os_install_port endp

_pal_vdd_os_enable_global proc near
    pushfd
    pushad
    cld
    mov edx,[esp+40]
    int 20h
    dd 00010097h              ; Enable_Global_Trapping (no result)
    popad
    popfd
    ret
_pal_vdd_os_enable_global endp
_LTEXT ends
end
