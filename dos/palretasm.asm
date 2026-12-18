; SPDX-License-Identifier: Apache-2.0
; Large-model cdecl, returns DX:AX with two independent observations.
.model large
.386
_TEXT segment word public use16 'CODE'
assume cs:_TEXT
public _pal_ret_run
_pal_ret_run proc far
    push bx
    push cx
    push si
    push di
    push bp
    push ds
    push es
    mov ax,0e7afh
    mov bx,5041h
    mov cx,4c56h
    mov dx,4152h
    mov si,offset fault_write
    mov di,cs
    int 2fh
    cmp ax,5254h
    jne short refused
    cmp bx,0271h
    jne short refused
    cmp cx,2
    jne short refused
    mov ax,0d000h
    mov es,ax
    mov ax,127bh
    mov dx,1234h
fault_write:
    db 26h,0c6h,06h,21h,00h,5ah ; MOV byte ptr ES:[21h],5Ah
    db 42h                      ; INC DX, exact one-byte encoding
    db 26h,8ah,26h,21h,00h      ; MOV AH,ES:[21h]
    db 42h                      ; INC DX, exact one-byte encoding
    jmp short done
refused:
    xor ax,ax
    xor dx,dx
done:
    pop es
    pop ds
    pop bp
    pop di
    pop si
    pop cx
    pop bx
    retf
_pal_ret_run endp
_TEXT ends
end
