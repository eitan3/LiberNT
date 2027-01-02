/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The amd64 return from a user-mode callback enables interrupts only where the caller's stack can be unwound
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include <ntoskrnl.h>
#include <hostrt.h>
#undef _disable
#undef _enable
#include <setjmp.h>
#include <signal.h>
#include <ucontext.h>
#include "amd64_callback_return.h"

C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm6) == ExXmm6);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm7) == ExXmm7);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm8) == ExXmm8);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm9) == ExXmm9);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm10) == ExXmm10);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm11) == ExXmm11);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm12) == ExXmm12);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm13) == ExXmm13);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm14) == ExXmm14);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Xmm15) == ExXmm15);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Rbp) == ExRbp);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Rbx) == ExRbx);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Rdi) == ExRdi);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, Rsi) == ExRsi);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, R12) == ExR12);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, R13) == ExR13);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, R14) == ExR14);
C_ASSERT(FIELD_OFFSET(KEXCEPTION_FRAME, R15) == ExR15);
C_ASSERT(sizeof(KEXCEPTION_FRAME) == KEXCEPTION_FRAME_LENGTH);

#define RETURN_ADDRESS 0x1230
#define STI 0xFB

extern void KiCallbackReturnHost(void *Stack, int Status) __asm__("KiCallbackReturn") __attribute__((sysv_abi));

static __attribute__((aligned(16))) unsigned char CallerStack[4096];
static __attribute__((aligned(16))) unsigned char SignalStack[65536];
static sigjmp_buf Done;
static greg_t AtEnable[NGREG];
static unsigned char Vectors[10][16];
static ULONG Enables;
static BOOLEAN Returned;

/* The privileged sti faults in this process */
static void Fault(int Signal, siginfo_t *Info, void *Argument)
{
    ucontext_t *Context = Argument;
    greg_t *Registers = Context->uc_mcontext.gregs;

    if (Registers[REG_RIP] != RETURN_ADDRESS && *(unsigned char *)Registers[REG_RIP] == STI)
    {
        memcpy(AtEnable, Registers, sizeof(AtEnable));
        memcpy(Vectors, &Context->uc_mcontext.fpregs->_xmm[6], sizeof(Vectors));
        Enables++;
        Registers[REG_RIP]++;
        return;
    }
    Returned = (Registers[REG_RIP] == RETURN_ADDRESS);
    siglongjmp(Done, 1);
}

int main(void)
{
    PKEXCEPTION_FRAME Frame = (PKEXCEPTION_FRAME)(CallerStack + 1024);
    struct sigaction Action = { .sa_sigaction = Fault, .sa_flags = SA_SIGINFO | SA_ONSTACK };
    stack_t Stack = { .ss_sp = SignalStack, .ss_size = sizeof(SignalStack) };
    ULONG i;

    memset(Frame, 0x5A, sizeof(*Frame));
    Frame->Rbp = 1;
    Frame->Rbx = 2;
    Frame->Rdi = 3;
    Frame->Rsi = 4;
    Frame->R12 = 5;
    Frame->R13 = 6;
    Frame->R14 = 7;
    Frame->R15 = 8;
    Frame->Return = RETURN_ADDRESS;
    HOST_CHECK(sigaltstack(&Stack, NULL) == 0);
    HOST_CHECK(sigaction(SIGSEGV, &Action, NULL) == 0);
    HOST_CHECK(sigaction(SIGBUS, &Action, NULL) == 0);
    if (sigsetjmp(Done, 1) == 0)
        __asm__ __volatile__("call *%0" : : "r"(KiCallbackReturnHost), "c"(Frame), "d"(STATUS_PENDING) : "memory", "rax");

    HOST_CHECK_MSG(Returned, "the callback does not return to its caller");
    HOST_CHECK_MSG(Enables == 1, "interrupts are enabled %lu times", (unsigned long)Enables);
    if (Enables == 1)
    {
        HOST_CHECK_MSG(AtEnable[REG_RSP] == (greg_t)(ULONG_PTR)&Frame->Return,
                       "the stack does not point to the return address, which a function without a prologue unwinds from");
        HOST_CHECK(AtEnable[REG_RBP] == 1 && AtEnable[REG_RBX] == 2 && AtEnable[REG_RDI] == 3 && AtEnable[REG_RSI] == 4);
        HOST_CHECK(AtEnable[REG_R12] == 5 && AtEnable[REG_R13] == 6 && AtEnable[REG_R14] == 7 && AtEnable[REG_R15] == 8);
        HOST_CHECK((NTSTATUS)AtEnable[REG_RAX] == STATUS_PENDING);
        for (i = 0; i < 10; i++)
            HOST_CHECK(Vectors[i][0] == 0x5A && Vectors[i][15] == 0x5A);
    }
    return HOST_CHECK_DONE();
}
