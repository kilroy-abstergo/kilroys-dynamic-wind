; Kilroy's own result filter. No C++ helper executes around the native getter.
; The getter has one RCX argument and no stack arguments (CDAL ID contract).
; Preserve EVERY native post-call register and RFLAGS except XMM0's low float.
; This is necessary for the game's LTCG callers, even for nominally volatile regs.
option casemap:none
EXTERN g_kilroy_next:QWORD
EXTERN g_kilroy_factor:DWORD
EXTERN g_kilroy_rise_limit:DWORD
EXTERN g_kilroy_peak_input:DWORD
EXTERN g_kilroy_hits:QWORD
EXTERN g_kilroy_sample:QWORD
.code
KilroyWindThunk PROC FRAME
    sub rsp, 38h
    .allocstack 38h
    .endprolog
    call QWORD PTR [g_kilroy_next]
    mov QWORD PTR [rsp+20h], rax
    mov QWORD PTR [rsp+28h], rdx
    pushfq
    pop rax
    mov QWORD PTR [rsp+30h], rax
    movd eax, xmm0
    mov edx, eax
    test eax, 80000000h
    jnz record_result
    and eax, 7f800000h
    cmp eax, 7f800000h
    je record_result
    ; Compare finite, nonnegative values only. EDX retains the original input.
    ; FLT_MAX leaves the native value untouched outside live dry Adaptive.
    ; Keep a best-effort high sample. A quiet caller later in the same
    ; frame should not train the worker to reduce other calls to zero.
    cmp edx, DWORD PTR [g_kilroy_peak_input]
    jbe compare_limit
    mov DWORD PTR [g_kilroy_peak_input], edx
compare_limit:
    cmp edx, DWORD PTR [g_kilroy_rise_limit]
    jbe scale_result
    minss xmm0, DWORD PTR [g_kilroy_rise_limit]
scale_result:
    cmp DWORD PTR [g_kilroy_factor], 3f800000h
    je record_result
    ; Legacy scalar multiply preserves all other XMM lanes and upper YMM state.
    mulss xmm0, DWORD PTR [g_kilroy_factor]
record_result:
    movd eax, xmm0
    shl rax, 32
    or rax, rdx
    mov QWORD PTR [g_kilroy_sample], rax
    lock inc QWORD PTR [g_kilroy_hits]
    push QWORD PTR [rsp+30h]
    popfq
    mov rax, QWORD PTR [rsp+20h]
    mov rdx, QWORD PTR [rsp+28h]
    lea rsp, [rsp+38h]
    ret
KilroyWindThunk ENDP
END
