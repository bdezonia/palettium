; SPDX-License-Identifier: Apache-2.0
; Real-mode DOS lab only. Run the observer on a private stack and
; pass the original registers, flags and interrupt frame to DOS.
.386
PALWATCH_CODE segment word public use16 'CODE'
assume cs:PALWATCH_CODE
extrn _pal_watch_idle:far
public _pal_watch_start, _pal_watch_stop
previous_vec dd 0
our_ds dw 0
saved_ss dw 0
saved_sp dw 0
vector_no db 28h
last_tick dw 0
active db 0
busy db 0
even
work_stack db 2048 dup (0)
work_top label word

_pal_watch_start proc far
    push bp
    mov bp,sp
    mov ax,[bp+6]             ; saved BP and far return
    pop bp
    push ds
    push es
    push bx
    push dx
    mov cs:our_ds,ds
    cmp ax,28h
    je select_vector
    cmp ax,1ch
    je select_vector
    cmp ax,16h
    jne start_failed
select_vector:
    mov cs:vector_no,al
    mov ah,35h
    mov al,cs:vector_no
    int 21h
    mov word ptr cs:previous_vec,bx
    mov word ptr cs:previous_vec+2,es
    mov ax,es
    test ax,ax
    jz start_done
    push cs
    pop ds
    mov dx,offset observer
    mov ah,25h
    mov al,cs:vector_no
    int 21h
    mov ah,35h
    mov al,cs:vector_no
    int 21h
    mov ax,es
    mov dx,cs
    cmp ax,dx
    jne start_failed
    cmp bx,offset observer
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
    mov ah,35h
    mov al,cs:vector_no
    int 21h
    mov ax,es
    mov dx,cs
    cmp ax,dx
    jne changed
    cmp bx,offset observer
    jne changed
    lds dx,cs:previous_vec
    mov ah,25h
    mov al,cs:vector_no
    int 21h
    mov ah,35h
    mov al,cs:vector_no
    int 21h
    cmp bx,word ptr cs:previous_vec
    jne changed
    mov ax,es
    cmp ax,word ptr cs:previous_vec+2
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

observer proc far
    pushf
    cli
    cmp cs:active,0
    je pass_on
    cmp cs:busy,0
    jne pass_on
    cmp cs:vector_no,16h
    jne sample_now
    ; Status only. Keep the original AX and flags for the BIOS handler.
    cmp ah,01h
    je check_tick
    cmp ah,11h
    jne pass_on
check_tick:
    push ax
    push ds
    mov ax,40h
    mov ds,ax
    mov ax,word ptr ds:[6ch]
    sub ax,cs:last_tick
    cmp ax,12
    jb skip_tick
    add cs:last_tick,ax
    pop ds
    pop ax
sample_now:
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
    ; Never open an interrupt window inside the timer chain.
    cmp cs:vector_no,1ch
    je invoke_observer
    sti
invoke_observer:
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
    jmp pass_on
skip_tick:
    pop ds
    pop ax
pass_on:
    popf
    jmp dword ptr cs:previous_vec
observer endp
PALWATCH_CODE ends
end
