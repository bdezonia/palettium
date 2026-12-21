; SPDX-License-Identifier: Apache-2.0
; Win3.1 priority VM event and SHELL_Event display-change transport.
.386p
.model flat
extrn _pal_display_event_native:near
extrn _pal_display_done_native:near
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public _pal_display_queue
public _pal_display_send
public PAL_DISPLAY_EVENT
public PAL_DISPLAY_DONE
_pal_display_queue proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    mov edx,[esp+44]
    mov eax,10h
    mov ecx,0bh
    mov esi,offset flat:PAL_DISPLAY_EVENT
    int 20h
    dd 00010014h
    popad
    popfd
    ret
_pal_display_queue endp
PAL_DISPLAY_EVENT proc near
    pushfd
    pushad
    cld
    push edx
    push ebx
    call _pal_display_event_native
    add esp,8
    popad
    popfd
    ret
PAL_DISPLAY_EVENT endp
_pal_display_send proc near
    pushfd
    pushad
    cld
    mov ebx,[esp+40]
    int 20h
    dd 00010005h
    jc short post_result
    mov edx,[esp+44]
    mov eax,[esp+48]
    mov ecx,041ah
    mov esi,offset flat:PAL_DISPLAY_DONE
    int 20h
    dd 00170002h
post_result:
    setnc al
    movzx eax,al
    mov [esp+28],eax
    popad
    popfd
    ret
_pal_display_send endp
PAL_DISPLAY_DONE proc near
    pushfd
    pushad
    cld
    setnc al
    movzx eax,al
    push eax
    push edx
    call _pal_display_done_native
    add esp,8
    popad
    popfd
    ret
PAL_DISPLAY_DONE endp
_LTEXT ends
end
