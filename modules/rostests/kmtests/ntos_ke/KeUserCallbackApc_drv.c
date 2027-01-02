/*
 * PROJECT:     LiberNT kernel-mode tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Calls back to user mode with a user APC pending and reads the registers of the thread while the APC is delivered
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <kmt_test.h>
#include "KeUserCallbackApc.h"

NTKERNELAPI NTSTATUS NTAPI PsGetContextThread(PETHREAD Thread, PCONTEXT Context, KPROCESSOR_MODE Mode);

typedef struct _CALLBACK_APC
{
    KAPC Apc;
    PCONTEXT Context;
    NTSTATUS Status;
    ULONG Calls;
} CALLBACK_APC, *PCALLBACK_APC;

static KMT_MESSAGE_HANDLER TestMessageHandler;

NTSTATUS
TestEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PCUNICODE_STRING RegistryPath,
    _Out_ PCWSTR *DeviceName,
    _Inout_ INT *Flags)
{
    PAGED_CODE();

    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(RegistryPath);

    *DeviceName = L"KeUserCallbackApc";
    *Flags = TESTENTRY_NO_EXCLUSIVE_DEVICE;
    KmtRegisterMessageHandler(0, NULL, TestMessageHandler);
    return STATUS_SUCCESS;
}

VOID
TestUnload(
    _In_ PDRIVER_OBJECT DriverObject)
{
    PAGED_CODE();

    UNREFERENCED_PARAMETER(DriverObject);
}

static
VOID
NTAPI
ApcKernelRoutine(
    _In_ PKAPC Apc,
    _Inout_ PKNORMAL_ROUTINE *NormalRoutine,
    _Inout_ PVOID *NormalContext,
    _Inout_ PVOID *SystemArgument1,
    _Inout_ PVOID *SystemArgument2)
{
    PCALLBACK_APC Callback = CONTAINING_RECORD(Apc, CALLBACK_APC, Apc);

    UNREFERENCED_PARAMETER(NormalRoutine);
    UNREFERENCED_PARAMETER(NormalContext);
    UNREFERENCED_PARAMETER(SystemArgument1);
    UNREFERENCED_PARAMETER(SystemArgument2);

    Callback->Calls++;
    Callback->Status = PsGetContextThread(PsGetCurrentThread(), Callback->Context, UserMode);
}

static
NTSTATUS
TestMessageHandler(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ ULONG ControlCode,
    _In_ PVOID Buffer OPTIONAL,
    _In_ SIZE_T InLength,
    _Inout_ PSIZE_T OutLength)
{
    PUSER_CALLBACK_APC Request = Buffer;
    ULONG Argument = CALLBACK_ARGUMENT;
    PCALLBACK_APC Callback;
    PVOID Result = NULL;
    ULONG ResultLength = 0;
    KEVENT NeverSignaled;

    PAGED_CODE();

    UNREFERENCED_PARAMETER(DeviceObject);

    if (ControlCode != IOCTL_USER_CALLBACK_APC || Request == NULL || InLength < sizeof(*Request) || *OutLength < sizeof(*Request))
        return STATUS_INVALID_PARAMETER;

    Callback = ExAllocatePoolWithTag(NonPagedPool, sizeof(*Callback), 'bCsU');
    if (Callback == NULL)
        return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(Callback, sizeof(*Callback));
    Callback->Context = Request->Context;
    Callback->Status = STATUS_PENDING;

    if (Request->ApcRoutine != NULL)
    {
        KeInitializeApc(&Callback->Apc,
                        KeGetCurrentThread(),
                        OriginalApcEnvironment,
                        ApcKernelRoutine,
                        NULL,
                        (PKNORMAL_ROUTINE)(ULONG_PTR)Request->ApcRoutine,
                        UserMode,
                        NULL);
        if (!KeInsertQueueApc(&Callback->Apc, NULL, NULL, IO_NO_INCREMENT))
        {
            ExFreePoolWithTag(Callback, 'bCsU');
            return STATUS_UNSUCCESSFUL;
        }

        /* The wait ends at once and leaves the APC pending until the thread goes to user mode */
        KeInitializeEvent(&NeverSignaled, NotificationEvent, FALSE);
        Request->WaitStatus = KeWaitForSingleObject(&NeverSignaled, UserRequest, UserMode, TRUE, NULL);
    }

    Request->CallbackStatus = KeUserModeCallback(0, &Argument, sizeof(Argument), &Result, &ResultLength);
    Request->AnswerLength = ResultLength;
    Request->Answer = 0;
    _SEH2_TRY
    {
        if (Result != NULL && ResultLength == sizeof(ULONG))
        {
            ProbeForRead(Result, sizeof(ULONG), sizeof(ULONG));
            Request->Answer = *(volatile ULONG *)Result;
        }
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        Request->AnswerLength = 0;
    }
    _SEH2_END;

    Request->KernelRoutineCalls = Callback->Calls;
    Request->ContextStatus = Callback->Status;
    if (Request->ApcRoutine == NULL || Callback->Calls != 0)
        ExFreePoolWithTag(Callback, 'bCsU');
    *OutLength = sizeof(*Request);
    return STATUS_SUCCESS;
}
