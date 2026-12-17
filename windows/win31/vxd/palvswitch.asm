; SPDX-License-Identifier: Apache-2.0
; Compile-only VMM global event schedule/cancel and callback.
; No task suspension, priority changes, VM execution or guest memory.
.386p
.model flat
extrn _pal_vdd_switch_event_native:near
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_vdd_os_schedule_switch
public _pal_vdd_os_cancel_switch
public PAL_VDD_SWITCH_EVENT
_pal_vdd_os_schedule_switch proc near
    pushfd
    pushad
    cld
    mov edx,[esp+40]
    mov esi,offset flat:PAL_VDD_SWITCH_EVENT
    int 20h
    dd 0001000eh
    mov [esp+28],esi
    popad
    popfd
    ret
_pal_vdd_os_schedule_switch endp
_pal_vdd_os_cancel_switch proc near
    pushfd
    pushad
    cld
    mov esi,[esp+40]
    int 20h
    dd 00010012h
    popad
    popfd
    ret
_pal_vdd_os_cancel_switch endp
; Native EBX=current VM, EDX=ticket. Ignore EBP client frame.
PAL_VDD_SWITCH_EVENT proc near
    pushfd
    pushad
    cld
    push edx
    push ebx
    call _pal_vdd_switch_event_native
    add esp,8
    cmp eax,1
    jne short switch_fatal
    popad
    popfd
    ret
switch_fatal:
    popad
    popfd
    cld
    xor eax,eax
    xor esi,esi
switch_stop:
    int 20h
    dd 000100beh
    jmp short switch_stop
PAL_VDD_SWITCH_EVENT endp
_LTEXT ends
end
