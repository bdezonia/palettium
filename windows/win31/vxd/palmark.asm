; SPDX-License-Identifier: Apache-2.0
; Deliberately terminate Enhanced startup at Device_Init with a DOS
; marker. Standalone diagnostic only; never install as a normal driver.
.386p
.model flat
_LDATA segment dword public use32 'DATA'
public PAL_DDB
PAL_DDB label byte
    dd 0
    dw 030ah
    dw 0
    db 1,0
    dw 0
    db 'PALMARK '
    dd 07fffffffh
    dd offset flat:PAL_CONTROL
    dd 0,0,0,0,0,0,0
_LDATA ends
_LTEXT segment dword public use32 'CODE'
assume cs:_LTEXT
public PAL_CONTROL
PAL_CONTROL proc near
    pushfd
    pushad
    cld
    cmp eax,1
    je short run_marker
    popad
    popfd
    clc
    ret
run_marker:
    push ebx
    int 20h
    dd 00010003h               ; Get_Sys_VM_Handle
    cmp ebx,[esp]
    pop edx
    jne short bad_handle
    test ebx,ebx
    jz short bad_handle
    call good_text
    db 'PALMARK v0230: system VM match',0
good_text:
    pop esi
    jmp short terminate
bad_handle:
    call bad_text
    db 'PALMARK v0230: system VM mismatch',0
bad_text:
    pop esi
terminate:
    xor eax,eax                 ; documented exit flags: no hang
    int 20h
    dd 000100beh               ; Fatal_Error_Handler, no return
    ; Defensive failure return only if service unexpectedly returns.
    popad
    popfd
    stc
    ret
PAL_CONTROL endp
_LTEXT ends
end
