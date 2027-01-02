/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests that NtContinue and NtRaiseException keep the registers that a context leaves out
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "precomp.h"

#define PARTIAL_EXCEPTION_CODE 0xE0005043

typedef struct _NONVOLATILE_REGISTERS
{
    ULONG64 Integer[8];
    M128A Vector[10];
} NONVOLATILE_REGISTERS, *PNONVOLATILE_REGISTERS;

C_ASSERT(FIELD_OFFSET(NONVOLATILE_REGISTERS, Vector) == 64);

DECLSPEC_ALIGN(16) NONVOLATILE_REGISTERS PartialIn, PartialOut;
ULONG64 PartialStack;

VOID
PartialCall(
    _In_ PVOID Service,
    _In_ PVOID Parameter1,
    _In_ PVOID Parameter2,
    _In_ PVOID Parameter3);

extern const UCHAR PartialLanding[];

static const char *const IntegerNames[] = { "rbx", "rbp", "rsi", "rdi", "r12", "r13", "r14", "r15" };
static NONVOLATILE_REGISTERS SeenRegisters;
static ULONG SeenCount;

static
VOID
FillRegisters(
    _Out_ PNONVOLATILE_REGISTERS Registers,
    _In_ ULONG64 Base)
{
    ULONG Index;

    for (Index = 0; Index < RTL_NUMBER_OF(Registers->Integer); Index++)
        Registers->Integer[Index] = Base + Index;
    for (Index = 0; Index < RTL_NUMBER_OF(Registers->Vector); Index++)
    {
        Registers->Vector[Index].Low = Base + 0x100 + Index;
        Registers->Vector[Index].High = Base + 0x200 + Index;
    }
}

static
VOID
CopyContextRegisters(
    _Inout_ PCONTEXT Context,
    _Inout_ PNONVOLATILE_REGISTERS Registers,
    _In_ BOOLEAN ToContext)
{
    PULONG64 Integer[] = { &Context->Rbx, &Context->Rbp, &Context->Rsi, &Context->Rdi,
                           &Context->R12, &Context->R13, &Context->R14, &Context->R15 };
    PM128A Vector = &Context->Xmm6;
    ULONG Index;

    for (Index = 0; Index < RTL_NUMBER_OF(Integer); Index++)
    {
        if (ToContext)
            *Integer[Index] = Registers->Integer[Index];
        else
            Registers->Integer[Index] = *Integer[Index];
    }
    if (ToContext)
        RtlCopyMemory(Vector, Registers->Vector, sizeof(Registers->Vector));
    else
        RtlCopyMemory(Registers->Vector, Vector, sizeof(Registers->Vector));
}

static
VOID
CheckRegisters(
    _In_ const char *Service,
    _In_ ULONG ContextFlags,
    _In_ PNONVOLATILE_REGISTERS Actual,
    _In_ PNONVOLATILE_REGISTERS InContext)
{
    PNONVOLATILE_REGISTERS Integers = (ContextFlags & CONTEXT_INTEGER & ~CONTEXT_AMD64) ? InContext : &PartialIn;
    PNONVOLATILE_REGISTERS Vectors = (ContextFlags & CONTEXT_FLOATING_POINT & ~CONTEXT_AMD64) ? InContext : &PartialIn;
    ULONG Index;

    for (Index = 0; Index < RTL_NUMBER_OF(Actual->Integer); Index++)
    {
        ok(Actual->Integer[Index] == Integers->Integer[Index], "%s, flags 0x%lx: %s is 0x%I64x, expected 0x%I64x\n",
           Service, ContextFlags, IntegerNames[Index], Actual->Integer[Index], Integers->Integer[Index]);
    }
    for (Index = 0; Index < RTL_NUMBER_OF(Actual->Vector); Index++)
    {
        ok(Actual->Vector[Index].Low == Vectors->Vector[Index].Low &&
           Actual->Vector[Index].High == Vectors->Vector[Index].High,
           "%s, flags 0x%lx: xmm%lu is 0x%I64x%016I64x, expected 0x%I64x%016I64x\n",
           Service, ContextFlags, Index + 6, Actual->Vector[Index].High, Actual->Vector[Index].Low,
           Vectors->Vector[Index].High, Vectors->Vector[Index].Low);
    }
}

static
LONG
CALLBACK
PartialHandler(
    _In_ PEXCEPTION_POINTERS ExceptionInfo)
{
    PCONTEXT Context = ExceptionInfo->ContextRecord;

    if (ExceptionInfo->ExceptionRecord->ExceptionCode != PARTIAL_EXCEPTION_CODE)
        return EXCEPTION_CONTINUE_SEARCH;

    CopyContextRegisters(Context, &SeenRegisters, FALSE);
    SeenCount++;
    Context->Rip = (ULONG64)PartialLanding;
    Context->Rsp = PartialStack;
    return EXCEPTION_CONTINUE_EXECUTION;
}

START_TEST(PartialContext)
{
    static const ULONG Flags[] =
    {
        CONTEXT_CONTROL,
        CONTEXT_CONTROL | CONTEXT_INTEGER,
        CONTEXT_CONTROL | CONTEXT_FLOATING_POINT,
        CONTEXT_FULL
    };
    DECLSPEC_ALIGN(16) UCHAR Stack[0x4000];
    NONVOLATILE_REGISTERS InContext;
    EXCEPTION_RECORD Record;
    CONTEXT Context;
    PVOID Handler;
    ULONG Index;

    FillRegisters(&PartialIn, 0x1111000011110000ULL);
    FillRegisters(&InContext, 0x2222000022220000ULL);

    for (Index = 0; Index < RTL_NUMBER_OF(Flags); Index++)
    {
        RtlCaptureContext(&Context);
        CopyContextRegisters(&Context, &InContext, TRUE);
        Context.ContextFlags = Flags[Index];
        Context.Rip = (ULONG64)PartialLanding;
        Context.Rsp = (ULONG64)&Stack[0x3000];
        RtlZeroMemory(&PartialOut, sizeof(PartialOut));
        PartialCall(NtContinue, &Context, NULL, NULL);
        CheckRegisters("NtContinue", Flags[Index], &PartialOut, &InContext);
    }

    Handler = RtlAddVectoredExceptionHandler(TRUE, PartialHandler);
    ok(Handler != NULL, "RtlAddVectoredExceptionHandler failed\n");
    if (Handler == NULL)
        return;

    for (Index = 0; Index < RTL_NUMBER_OF(Flags); Index++)
    {
        RtlCaptureContext(&Context);
        CopyContextRegisters(&Context, &InContext, TRUE);
        Context.ContextFlags = Flags[Index];
        Context.Rip = (ULONG64)PartialLanding;
        Context.Rsp = (ULONG64)&Stack[0x3000];
        RtlZeroMemory(&Record, sizeof(Record));
        Record.ExceptionCode = PARTIAL_EXCEPTION_CODE;
        Record.ExceptionAddress = (PVOID)PartialLanding;
        SeenCount = 0;
        RtlZeroMemory(&SeenRegisters, sizeof(SeenRegisters));
        PartialCall(NtRaiseException, &Record, &Context, (PVOID)TRUE);
        ok_eq_ulong(SeenCount, 1UL);
        CheckRegisters("NtRaiseException", Flags[Index], &SeenRegisters, &InContext);
    }
    RtlRemoveVectoredExceptionHandler(Handler);
}
