; Original Palettium Win16 bridge for the observed VDDS3764.386 PM ABI.
; Real 386 registers are required even in a 16-bit segment. No donor code.
.386

_DATA segment word public use16 'DATA'
api_entry dd 0
vm_id dw 0
call_result dw 0
; VDD retains DS:SI, both EDX offsets and ES:DI. No selector participates
; in legacy GP-fault patching; the driver uses explicitly bounded banks.
fault_state dw 0,0,0
fault_selectors dw 14 dup (0)
; Bit 0 requests capture of S3 extended registers (CR40/53/58–5A).
; It is chipset-dependent in the donor, not a hardware-blit switch.
; OEM sets bit 1 after engine initialization and VDD clears it on mode loss.
mode_flags dw 1
engine_busy db 0               ; no asynchronous host-to-engine transfer
_DATA ends
DGROUP group _DATA

PALS3VDD_CODE segment word public use16 'CODE'
assume cs:PALS3VDD_CODE, ds:DGROUP
public _pal_s3_vdd_lookup, _pal_s3_vdd_assist
public _pal_s3_vdd_register, _pal_s3_vdd_capture
extrn _pal_s3_vdd_restore_event:far

; Win16 cdecl return in AX; preserve all other 386 register halves,
; flags, and segment registers. DS may not be the driver's at entry.
save_context macro
    pushfd
    pushad
    push ds
    push es
    push fs
    push gs
    mov ax,DGROUP
    mov ds,ax
    cld
endm
restore_context macro
    pop gs
    pop fs
    pop es
    pop ds
    popad
    popfd
endm
return_result macro
    restore_context
    push ds
    mov ax,DGROUP
    mov ds,ax
    mov ax,call_result
    pop ds
    retf
endm

_pal_s3_vdd_lookup proc far
    save_context
    mov call_result,0
    xor eax,eax
    mov es,ax
    xor edi,edi
    mov ax,1684h
    mov ebx,000ah
    push ds
    int 2fh
    pop ds
    mov ax,es
    or ax,ax
    jz lookup_done
    mov word ptr api_entry,di
    mov word ptr api_entry+2,ax
    mov eax,1683h
    xor ebx,ebx
    push ds
    int 2fh
    pop ds
    or bx,bx
    jz lookup_done
    mov vm_id,bx
    mov call_result,1
lookup_done:
    return_result
_pal_s3_vdd_lookup endp

; One WORD cdecl argument: 1 enables assisted save/restore, 0 disables.
; Return AL zero-extended as a diagnostic only (the OEM ignores AL).
_pal_s3_vdd_assist proc far
    push bp
    mov bp,sp
    save_context
    mov eax,4007h
    cmp word ptr [bp+6],0
    je assist_call
    mov ax,4000h
assist_call:
    push ds
    int 2fh
    pop ds
    movzx ax,al
    mov call_result,ax
    restore_context
    pop bp
    push ds
    mov ax,DGROUP
    mov ds,ax
    mov ax,call_result
    pop ds
    retf
_pal_s3_vdd_assist endp

_pal_s3_vdd_register proc far
    save_context
    ; Service 0A: EAX function, EBX client VM, ECX visible byte count,
    ; EDX two DS offsets, DS:SI resident state, ES:DI mode callback.
    mov eax,0ah
    movzx ebx,vm_id
    mov ecx,307200
    mov edx,0
    mov dx,offset mode_flags
    shl edx,16
    mov dx,offset engine_busy
    mov esi,0
    mov si,offset fault_state
    push cs
    pop es
    mov edi,0
    mov di,offset restore_callback
    push ds
    call dword ptr api_entry
    pop ds
    mov call_result,0
    jc register_done
    mov call_result,1
register_done:
    return_result
_pal_s3_vdd_register endp

; One WORD argument: engine registers prepared (0 or 1).
; The retained flag follows mode reinitialization, not the INI alone.
_pal_s3_vdd_capture proc far
    push bp
    mov bp,sp
    save_context
    mov mode_flags,1
    cmp word ptr [bp+6],0
    je capture_call
    mov mode_flags,3
capture_call:
    mov eax,0dh
    movzx ebx,vm_id
    push ds
    call dword ptr api_entry
    pop ds
    restore_context
    pop bp
    retf
_pal_s3_vdd_capture endp

; VDD uses nested protected-mode execution, not a C call or interrupt.
; Preserve the client stack and full register/flag context; establish our
; own DS and clear DF for ordinary C. No trace, USER, GDI or DOS call.
restore_callback proc far
    save_context
    call _pal_s3_vdd_restore_event
    restore_context
    retf
restore_callback endp

PALS3VDD_CODE ends
end
