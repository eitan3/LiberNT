/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Code of the ThreadContextRegisters test that runs with a known value in every register
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <asm.inc>

.code

EXTERN _TcrIn:DWORD
EXTERN _TcrOut:DWORD
EXTERN _TcrStack:DWORD
EXTERN _TcrWait:DWORD
EXTERN _TcrEvent:DWORD

MACRO(LoadRegisters)
    lea eax, _TcrIn
    movaps xmm0, [eax + 48]
    movaps xmm1, [eax + 64]
    movaps xmm2, [eax + 80]
    movaps xmm3, [eax + 96]
    movaps xmm4, [eax + 112]
    movaps xmm5, [eax + 128]
    movaps xmm6, [eax + 144]
    movaps xmm7, [eax + 160]
    push dword ptr [eax + 32]
    popfd
    mov ecx, [eax + 4]
    mov edx, [eax + 8]
    mov ebx, [eax + 12]
    mov ebp, [eax + 20]
    mov esi, [eax + 24]
    mov edi, [eax + 28]
    mov eax, [eax]
ENDM

/* VOID __cdecl TcrRun(ULONG Mode): 0 spins, 1 waits, 2 breaks */
PUBLIC _TcrRun
_TcrRun:
    mov ecx, [esp + 4]
    push ebx
    push ebp
    push esi
    push edi
    mov dword ptr [_TcrStack], esp
    cmp ecx, 1
    je TcrRunWait
    cmp ecx, 2
    je TcrRunBreak

    LoadRegisters
PUBLIC _TcrSpin
_TcrSpin:
    jmp _TcrSpin
PUBLIC _TcrSpinExit
_TcrSpinExit:
    jmp TcrStore

TcrRunWait:
    push 0
    push 0
    push dword ptr [_TcrEvent]
    LoadRegisters
    call dword ptr [_TcrWait]
    jmp TcrStore

TcrRunBreak:
    LoadRegisters
PUBLIC _TcrBreak
_TcrBreak:
    int 3
    nop

TcrStore:
    mov dword ptr [_TcrOut], eax
    lea eax, _TcrOut
    mov [eax + 4], ecx
    mov [eax + 8], edx
    mov [eax + 12], ebx
    mov [eax + 16], esp
    mov [eax + 20], ebp
    mov [eax + 24], esi
    mov [eax + 28], edi
    mov esp, dword ptr [_TcrStack]
    pushfd
    pop dword ptr [eax + 32]
    movaps [eax + 48], xmm0
    movaps [eax + 64], xmm1
    movaps [eax + 80], xmm2
    movaps [eax + 96], xmm3
    movaps [eax + 112], xmm4
    movaps [eax + 128], xmm5
    movaps [eax + 144], xmm6
    movaps [eax + 160], xmm7
    cld
    pop edi
    pop esi
    pop ebp
    pop ebx
    ret

END
