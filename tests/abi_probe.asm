option casemap:none
EXTERN KilroyWindThunk:PROC
.code
; A synthetic native leaf getter with observable volatile-register outputs.
; RCX is a pointer to four floats. No copied game code is used.
KilroyFakeGetter PROC
    movups xmm0, XMMWORD PTR [rcx]
    movups xmm1, XMMWORD PTR [rcx]
    movups xmm2, XMMWORD PTR [rcx]
    movups xmm3, XMMWORD PTR [rcx]
    movups xmm4, XMMWORD PTR [rcx]
    movups xmm5, XMMWORD PTR [rcx]
    mov rax, 1111222233334444h
    mov rdx, 2222333344445555h
    mov r8, 3333444455556666h
    mov r9, 4444555566667777h
    mov r10, 5555666677778888h
    mov r11, 6666777788889999h
    cmp rax, rdx
    ret
KilroyFakeGetter ENDP
; RCX = output, RDX = input, R8 = 0 for native or 1 for filtered.
KilroyProbe PROC FRAME
    push rbx
    .pushreg rbx
    sub rsp, 20h
    .allocstack 20h
    .endprolog
    mov rbx, rcx
    mov rcx, rdx
    test r8, r8
    jz native_call
    call KilroyWindThunk
    jmp capture
native_call:
    call KilroyFakeGetter
capture:
    mov QWORD PTR [rbx], rax
    mov QWORD PTR [rbx+8], rcx
    mov QWORD PTR [rbx+16], rdx
    mov QWORD PTR [rbx+24], r8
    mov QWORD PTR [rbx+32], r9
    mov QWORD PTR [rbx+40], r10
    mov QWORD PTR [rbx+48], r11
    pushfq
    pop QWORD PTR [rbx+56]
    movups XMMWORD PTR [rbx+64], xmm0
    movups XMMWORD PTR [rbx+80], xmm1
    movups XMMWORD PTR [rbx+96], xmm2
    movups XMMWORD PTR [rbx+112], xmm3
    movups XMMWORD PTR [rbx+128], xmm4
    movups XMMWORD PTR [rbx+144], xmm5
    add rsp, 20h
    pop rbx
    ret
KilroyProbe ENDP
END
