/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     No interrupt sees a thread that returns from a user-mode callback with the caller's frame and the callback's stack
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include "ntos/ke/callout.c"
#include <hostrt.h>
#include <setjmp.h>

static KTHREAD Thread;
static KTRAP_FRAME CallerFrame, CallbackFrame;
static KCALLOUT_FRAME Callout;
static BOOLEAN InterruptsOn;
static ULONG Returns, HalfSwitched;
static PVOID Result;
static ULONG ResultLength;
static jmp_buf Caller;

PKTHREAD NTAPI KeGetCurrentThread(VOID) { return &Thread; }

/* The code still runs on the callback's stack here: an APC would unwind it towards the frame that the thread names */
static VOID InterruptArrives(VOID)
{
    if (Thread.TrapFrame != &CallbackFrame || Thread.CallbackStack != &Callout)
        HalfSwitched++;
}

VOID _disable(VOID) { InterruptArrives(); InterruptsOn = FALSE; }
VOID _enable(VOID) { InterruptsOn = TRUE; InterruptArrives(); }

VOID
KiLeaveCallout(PKTHREAD Target, PKCALLOUT_FRAME CalloutFrame, PKTRAP_FRAME TrapFrame, NTSTATUS Status)
{
    HOST_CHECK(Target == &Thread && CalloutFrame == &Callout && TrapFrame == &CallerFrame && Status == STATUS_PENDING);
    HOST_CHECK_MSG(!InterruptsOn, "the thread leaves the callback with interrupts on");
    Target->CallbackStack = (PVOID)CalloutFrame->CallbackStack;
}

DECLSPEC_NORETURN VOID FASTCALL
KiCallbackReturn(PVOID Stack, NTSTATUS Status)
{
    HOST_CHECK(Stack == KI_CALLOUT_RETURN_STACK(&Callout) && Status == STATUS_PENDING);
    HOST_CHECK(Thread.TrapFrame == &CallerFrame);
    HOST_CHECK_MSG(!InterruptsOn, "the stack switches with interrupts on");
    Returns++;
    longjmp(Caller, 1);
}

int main(VOID)
{
    HOST_CHECK(NtCallbackReturn(NULL, 0, STATUS_SUCCESS) == STATUS_NO_CALLBACK_ACTIVE);
    HOST_CHECK(Returns == 0);

    Callout.OutputBuffer = (ULONG_PTR)&Result;
    Callout.OutputLength = (ULONG_PTR)&ResultLength;
    Callout.TrapFrame = (ULONG_PTR)&CallerFrame;
    Thread.CallbackStack = &Callout;
    Thread.TrapFrame = &CallbackFrame;
    InterruptsOn = TRUE;
    if (setjmp(Caller) == 0)
        NtCallbackReturn(&Thread, 24, STATUS_PENDING);

    HOST_CHECK(Returns == 1);
    HOST_CHECK(Result == &Thread && ResultLength == 24);
    HOST_CHECK_MSG(HalfSwitched == 0, "%lu interrupts find the caller's frame on the callback's stack", (unsigned long)HalfSwitched);
    return HOST_CHECK_DONE();
}
