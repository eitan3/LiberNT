/*
 * PROJECT:     LiberNT Kernel
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Entry points of the exception services where the system call entry saves every register
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <ntoskrnl.h>

NTSTATUS
NTAPI
NtContinue(
    _In_ PCONTEXT Context,
    _In_ BOOLEAN TestAlert)
{
    return KiContinueService(Context, TestAlert, NULL);
}

NTSTATUS
NTAPI
NtContinueEx(
    _In_ PCONTEXT Context,
    _In_opt_ PKCONTINUE_ARGUMENT ContinueArgument)
{
    return KiContinueExService(Context, ContinueArgument, NULL);
}

NTSTATUS
NTAPI
NtRaiseException(
    _In_ PEXCEPTION_RECORD ExceptionRecord,
    _In_ PCONTEXT Context,
    _In_ BOOLEAN SearchFrames)
{
    return KiRaiseExceptionService(ExceptionRecord, Context, SearchFrames, NULL);
}
