; SPDX-License-Identifier: Apache-2.0
; Real-mode DOS lab only. Run the observer on a private stack and
; pass the original registers, flags and interrupt frame to DOS.
.386
PALWATCH_CODE segment word public use16 'CODE'
assume cs:PALWATCH_CODE
extrn _pal_watch_idle:far
public _pal_watch_start, _pal_watch_stop
old28 dd 0
our_ds dw 0
saved_ss dw 0
saved_sp dw 0
active db 0
busy db 0
even
work_stack db 2048 dup (0)
work_top label word

_pal_watch_start proc far
    push ds
    push es
    push bx
    push dx
    mov cs:our_ds,ds
    mov ax,3528h
    int 21h
    mov word ptr cs:old28,bx
    mov word ptr cs:old28+2,es
    mov ax,es
    test ax,ax
    jz start_done
    push cs
    pop ds
    mov dx,offset idle28
    mov ax,2528h
    int 21h
    mov ax,3528h
    int 21h
    mov ax,es
    mov dx,cs
    cmp ax,dx
    jne start_failed
    cmp bx,offset idle28
    jne start_failed
    mov cs:active,1
    mov ax,1
    jmp start_done
start_failed:
    xor ax,ax
start_done:
    pop dx
    pop bx
    pop es
    pop ds
    retf
_pal_watch_start endp

_pal_watch_stop proc far
    mov cs:active,0
    push ds
    push es
    push bx
    push dx
    mov ax,3528h
    int 21h
    mov ax,es
    mov dx,cs
    cmp ax,dx
    jne changed
    cmp bx,offset idle28
    jne changed
    lds dx,cs:old28
    mov ax,2528h
    int 21h
    mov ax,3528h
    int 21h
    cmp bx,word ptr cs:old28
    jne changed
    mov ax,es
    cmp ax,word ptr cs:old28+2
    jne changed
    mov ax,1
    jmp stop_done
changed:
    xor ax,ax
stop_done:
    pop dx
    pop bx
    pop es
    pop ds
    retf
_pal_watch_stop endp

idle28 proc far
    pushf
    cli
    cmp cs:active,0
    je chain28
    cmp cs:busy,0
    jne chain28
    mov cs:busy,1
    mov cs:saved_ss,ss
    mov cs:saved_sp,sp
    push cs
    pop ss
    mov sp,offset work_top
    pushad
    push ds
    push es
    push fs
    push gs
    mov ds,cs:our_ds
    cld
    sti
    call _pal_watch_idle
    cli
    pop gs
    pop fs
    pop es
    pop ds
    popad
    mov ss,cs:saved_ss
    mov sp,cs:saved_sp
    mov cs:busy,0
chain28:
    popf
    jmp dword ptr cs:old28
idle28 endp
PALWATCH_CODE ends
end
