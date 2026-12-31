; SPDX-License-Identifier: Apache-2.0
.386
PALSNAP_CODE segment word public use16 'CODE'
assume cs:PALSNAP_CODE
public _pal_snap_send, _pal_snap_font
; ES:BP from BIOS becomes a far pointer in DX:AX.
_pal_snap_font proc far
    push bp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    mov ax,1130h
    mov bx,0600h
    int 10h
    mov ax,bp
    mov dx,es
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf
_pal_snap_font endp

; far cdecl (entry, offset, data0, data1, data2). No client pointers
; are passed to ring zero. The provider returns a signature in AX.
_pal_snap_send proc far
    push bp
    mov bp,sp
    push ds
    push es
    push si
    push di
    push bx
    push cx
    push dx
    mov cx,[bp+10]
    mov dx,[bp+12]
    mov si,[bp+14]
    mov di,[bp+16]
    mov ax,5036h
    mov bx,444fh
    call dword ptr [bp+6]
    pop dx
    pop cx
    pop bx
    pop di
    pop si
    pop es
    pop ds
    pop bp
    retf
_pal_snap_send endp
PALSNAP_CODE ends
end
