; SPDX-License-Identifier: Apache-2.0
; Five milliseconds of the specified VM's execution time. EDX is an
; opaque ticket. The callback does not retain or touch a client frame.
.386p
.model flat
extrn _pal_timer_expired:near
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_timer_arm
public _pal_timer_cancel
public PAL_TIMER_EVENT
_pal_timer_arm proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov edx,[esp+44]
    mov eax,5
    mov esi,offset flat:PAL_TIMER_EVENT
    int 20h
    dd 0001003dh
    mov [esp+28],esi
    popad
    popfd
    ret
_pal_timer_arm endp
_pal_timer_cancel proc near
    pushfd
    pushad
    cld
    mov esi,[esp+40]
    int 20h
    dd 0001003eh
    popad
    popfd
    ret
_pal_timer_cancel endp
PAL_TIMER_EVENT proc near
    pushfd
    pushad
    cld
    push ebx
    push edx
    call _pal_timer_expired
    add esp,8
    popad
    popfd
    ret
PAL_TIMER_EVENT endp
_LTEXT ends
end
