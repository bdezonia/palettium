; SPDX-License-Identifier: Apache-2.0
; Caller's interval in milliseconds of the specified VM's execution time. EDX is an
; opaque ticket. The callback does not retain or touch a client frame.
.386p
.model flat
extrn _pal_timer_expired:near
extrn _pal_poll_observe:near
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
    mov eax,[esp+48]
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
; Observe BIOS keyboard-status calls. Reflect every interrupt and leave
; both the V86 client frame and the native registers untouched.
public _pal_poll_install
public PAL_POLL_INT16
public _pal_poll_lock
public _pal_poll_unlock
_pal_poll_install proc near
    pushfd
    pushad
    cld
    mov eax,16h
    mov esi,offset flat:PAL_POLL_INT16
    int 20h
    dd 00010041h
    setnc al
    movzx eax,al
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_poll_install endp
PAL_POLL_INT16 proc near
    pushfd
    pushad
    cld
    movzx eax,byte ptr [ebp+1dh]
    push eax
    push ebx
    call _pal_poll_observe
    add esp,8
    popad
    popfd
    stc
    ret
PAL_POLL_INT16 endp
_pal_poll_lock proc near
    pushfd
    pop eax
    cli
    ret
_pal_poll_lock endp
_pal_poll_unlock proc near
    push dword ptr [esp+4]
    popfd
    ret
_pal_poll_unlock endp
_LTEXT ends
end
