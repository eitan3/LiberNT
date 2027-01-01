/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Code of the ThreadContextRegisters test that runs with a known value in every register
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <asm.inc>
#include <ksamd64.inc>

.code64

EXTERN TcrIn:QWORD
EXTERN TcrOut:QWORD
EXTERN TcrStack:QWORD
EXTERN TcrWait:QWORD

MACRO(LoadRegisters)
    lea rax, TcrIn[rip]
    movaps xmm0, [rax + 144]
    movaps xmm1, [rax + 160]
    movaps xmm2, [rax + 176]
    movaps xmm3, [rax + 192]
    movaps xmm4, [rax + 208]
    movaps xmm5, [rax + 224]
    movaps xmm6, [rax + 240]
    movaps xmm7, [rax + 256]
    movaps xmm8, [rax + 272]
    movaps xmm9, [rax + 288]
    movaps xmm10, [rax + 304]
    movaps xmm11, [rax + 320]
    movaps xmm12, [rax + 336]
    movaps xmm13, [rax + 352]
    movaps xmm14, [rax + 368]
    movaps xmm15, [rax + 384]
    push qword ptr [rax + 128]
    popfq
    mov rcx, [rax + 8]
    mov rdx, [rax + 16]
    mov rbx, [rax + 24]
    mov rbp, [rax + 40]
    mov rsi, [rax + 48]
    mov rdi, [rax + 56]
    mov r8, [rax + 64]
    mov r9, [rax + 72]
    mov r10, [rax + 80]
    mov r11, [rax + 88]
    mov r12, [rax + 96]
    mov r13, [rax + 104]
    mov r14, [rax + 112]
    mov r15, [rax + 120]
    mov rax, [rax]
ENDM

/* VOID TcrRun(ULONG Mode): 0 spins, 1 waits, 2 breaks */
PUBLIC TcrRun
.PROC TcrRun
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

    mov TcrStack[rip], rsp
    cmp ecx, 1
    je TcrRunWait
    cmp ecx, 2
    je TcrRunBreak

    LoadRegisters
PUBLIC TcrSpin
TcrSpin:
    jmp TcrSpin
PUBLIC TcrSpinExit
TcrSpinExit:
    jmp TcrStore

TcrRunWait:
    LoadRegisters
    call qword ptr TcrWait[rip]
    jmp TcrStore

TcrRunBreak:
    LoadRegisters
PUBLIC TcrBreak
TcrBreak:
    int 3
    nop

TcrStore:
    mov TcrOut[rip], rax
    lea rax, TcrOut[rip]
    mov [rax + 8], rcx
    mov [rax + 16], rdx
    mov [rax + 24], rbx
    mov [rax + 32], rsp
    mov [rax + 40], rbp
    mov [rax + 48], rsi
    mov [rax + 56], rdi
    mov [rax + 64], r8
    mov [rax + 72], r9
    mov [rax + 80], r10
    mov [rax + 88], r11
    mov [rax + 96], r12
    mov [rax + 104], r13
    mov [rax + 112], r14
    mov [rax + 120], r15
    mov rsp, TcrStack[rip]
    pushfq
    pop qword ptr [rax + 128]
    movaps [rax + 144], xmm0
    movaps [rax + 160], xmm1
    movaps [rax + 176], xmm2
    movaps [rax + 192], xmm3
    movaps [rax + 208], xmm4
    movaps [rax + 224], xmm5
    movaps [rax + 240], xmm6
    movaps [rax + 256], xmm7
    movaps [rax + 272], xmm8
    movaps [rax + 288], xmm9
    movaps [rax + 304], xmm10
    movaps [rax + 320], xmm11
    movaps [rax + 336], xmm12
    movaps [rax + 352], xmm13
    movaps [rax + 368], xmm14
    movaps [rax + 384], xmm15
    cld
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
