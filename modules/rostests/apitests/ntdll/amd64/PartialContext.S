/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Code of the PartialContext test that calls a service with a known value in every nonvolatile register
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <asm.inc>
#include <ksamd64.inc>

.code64

EXTERN PartialIn:QWORD
EXTERN PartialOut:QWORD
EXTERN PartialStack:QWORD

/* VOID PartialCall(PVOID Service, PVOID Parameter1, PVOID Parameter2, PVOID Parameter3) */
PUBLIC PartialCall
.PROC PartialCall
    push rbx
    .PUSHREG rbx
    push rbp
    .PUSHREG rbp
    push rsi
    .PUSHREG rsi
    push rdi
    .PUSHREG rdi
    push r12
    .PUSHREG r12
    push r13
    .PUSHREG r13
    push r14
    .PUSHREG r14
    push r15
    .PUSHREG r15
    sub rsp, 200
    .ALLOCSTACK 200
    movaps [rsp + 32], xmm6
    .SAVEXMM128 xmm6, 32
    movaps [rsp + 48], xmm7
    .SAVEXMM128 xmm7, 48
    movaps [rsp + 64], xmm8
    .SAVEXMM128 xmm8, 64
    movaps [rsp + 80], xmm9
    .SAVEXMM128 xmm9, 80
    movaps [rsp + 96], xmm10
    .SAVEXMM128 xmm10, 96
    movaps [rsp + 112], xmm11
    .SAVEXMM128 xmm11, 112
    movaps [rsp + 128], xmm12
    .SAVEXMM128 xmm12, 128
    movaps [rsp + 144], xmm13
    .SAVEXMM128 xmm13, 144
    movaps [rsp + 160], xmm14
    .SAVEXMM128 xmm14, 160
    movaps [rsp + 176], xmm15
    .SAVEXMM128 xmm15, 176
    .ENDPROLOG

    mov PartialStack[rip], rsp
    mov rax, rcx
    mov rcx, rdx
    mov rdx, r8
    mov r8, r9
    lea r10, PartialIn[rip]
    mov rbx, [r10 + 0]
    mov rbp, [r10 + 8]
    mov rsi, [r10 + 16]
    mov rdi, [r10 + 24]
    mov r12, [r10 + 32]
    mov r13, [r10 + 40]
    mov r14, [r10 + 48]
    mov r15, [r10 + 56]
    movaps xmm6, [r10 + 64]
    movaps xmm7, [r10 + 80]
    movaps xmm8, [r10 + 96]
    movaps xmm9, [r10 + 112]
    movaps xmm10, [r10 + 128]
    movaps xmm11, [r10 + 144]
    movaps xmm12, [r10 + 160]
    movaps xmm13, [r10 + 176]
    movaps xmm14, [r10 + 192]
    movaps xmm15, [r10 + 208]
    call rax

PUBLIC PartialLanding
PartialLanding:
    lea r10, PartialOut[rip]
    mov [r10 + 0], rbx
    mov [r10 + 8], rbp
    mov [r10 + 16], rsi
    mov [r10 + 24], rdi
    mov [r10 + 32], r12
    mov [r10 + 40], r13
    mov [r10 + 48], r14
    mov [r10 + 56], r15
    movaps [r10 + 64], xmm6
    movaps [r10 + 80], xmm7
    movaps [r10 + 96], xmm8
    movaps [r10 + 112], xmm9
    movaps [r10 + 128], xmm10
    movaps [r10 + 144], xmm11
    movaps [r10 + 160], xmm12
    movaps [r10 + 176], xmm13
    movaps [r10 + 192], xmm14
    movaps [r10 + 208], xmm15
    mov rsp, PartialStack[rip]
    movaps xmm6, [rsp + 32]
    movaps xmm7, [rsp + 48]
    movaps xmm8, [rsp + 64]
    movaps xmm9, [rsp + 80]
    movaps xmm10, [rsp + 96]
    movaps xmm11, [rsp + 112]
    movaps xmm12, [rsp + 128]
    movaps xmm13, [rsp + 144]
    movaps xmm14, [rsp + 160]
    movaps xmm15, [rsp + 176]
    add rsp, 200
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    ret
.ENDP

END
