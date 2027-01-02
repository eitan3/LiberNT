/*
 * PROJECT:     LiberNT kernel-mode tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A user APC that is pending when a user-mode callback starts runs before the callback, which then runs normally
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <kmt_test.h>
#include <ndk/kefuncs.h>
#include <ndk/pstypes.h>
#include "KeUserCallbackApc.h"

static ULONG Order, ApcOrder, CallbackOrder, CallbackLength, CallbackArgument;

static VOID NTAPI ApcRoutine(PVOID NormalContext, PVOID Argument1, PVOID Argument2)
{
    UNREFERENCED_PARAMETER(NormalContext);
    UNREFERENCED_PARAMETER(Argument1);
    UNREFERENCED_PARAMETER(Argument2);
    ApcOrder = ++Order;
}

static NTSTATUS NTAPI Callback(PVOID Argument, ULONG Length)
{
    ULONG Answer = CALLBACK_ANSWER;

    CallbackOrder = ++Order;
    CallbackLength = Length;
    CallbackArgument = *(PULONG)Argument;
    return NtCallbackReturn(&Answer, sizeof(Answer), CALLBACK_STATUS);
}

static ULONG_PTR ProgramCounter(const CONTEXT *Context)
{
#if defined(_M_AMD64)
    return Context->Rip;
#elif defined(_M_IX86)
    return Context->Eip;
#else
    return Context->Pc;
#endif
}

static void TestCallback(HANDLE Device, BOOL Apc)
{
    USER_CALLBACK_APC Request = { 0 };
    ULONG_PTR Dispatcher = (ULONG_PTR)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "KiUserCallbackDispatcher");
    DWORD Length = sizeof(Request);
    CONTEXT Context = { 0 };
    OVERLAPPED Overlapped = { 0 };
    BOOL Done;

    Order = ApcOrder = CallbackOrder = CallbackLength = CallbackArgument = 0;
    Request.ApcRoutine = Apc ? (PVOID)(ULONG_PTR)ApcRoutine : NULL;
    Context.ContextFlags = CONTEXT_FULL;
    Request.Context = &Context;
    Done = DeviceIoControl(Device, KMT_MAKE_CODE(IOCTL_USER_CALLBACK_APC), &Request, sizeof(Request), &Request,
                           sizeof(Request), &Length, &Overlapped);
    ok(Done, "APC %d: the request failed: %lu\n", Apc, GetLastError());
    if (!Done)
        return;

    ok_eq_hex(Request.CallbackStatus, CALLBACK_STATUS);
    ok_eq_ulong(Request.AnswerLength, (ULONG)sizeof(ULONG));
    ok_eq_hex(Request.Answer, CALLBACK_ANSWER);
    ok_eq_ulong(CallbackLength, (ULONG)sizeof(ULONG));
    ok_eq_hex(CallbackArgument, CALLBACK_ARGUMENT);
    ok_eq_ulong(CallbackOrder, Apc ? 2UL : 1UL);
    ok_eq_ulong(ApcOrder, Apc ? 1UL : 0UL);
    ok_eq_ulong(Request.KernelRoutineCalls, Apc ? 1UL : 0UL);
    if (!Apc)
        return;

    ok_eq_hex(Request.WaitStatus, STATUS_USER_APC);
    ok_eq_hex(Request.ContextStatus, STATUS_SUCCESS);
    ok(ProgramCounter(&Context) == Dispatcher, "the thread is at %p, not at the callback dispatcher %p\n",
       (PVOID)ProgramCounter(&Context), (PVOID)Dispatcher);
}

START_TEST(KeUserCallbackApc)
{
    PVOID Table[1] = { (PVOID)(ULONG_PTR)Callback };
    PPEB Peb = NtCurrentTeb()->ProcessEnvironmentBlock;
    PVOID PreviousTable;
    HANDLE Device;
    DWORD Error;
    ULONG i;

    Error = KmtLoadAndOpenDriver(L"KeUserCallbackApc", FALSE);
    ok_eq_int(Error, ERROR_SUCCESS);
    if (Error)
        return;

    /* A request on a synchronous handle runs in a critical region, where a callback may not start */
    Device = CreateFileW(L"\\\\.\\Global\\GLOBALROOT\\Device\\Kmtest-KeUserCallbackApc",
                         GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    ok(Device != INVALID_HANDLE_VALUE, "the device could not be opened: %lu\n", GetLastError());
    if (Device != INVALID_HANDLE_VALUE)
    {
        PreviousTable = Peb->KernelCallbackTable;
        Peb->KernelCallbackTable = Table;
        for (i = 0; i < 3; i++)
        {
            TestCallback(Device, FALSE);
            TestCallback(Device, TRUE);
        }
        Peb->KernelCallbackTable = PreviousTable;
        CloseHandle(Device);
    }

    KmtCloseDriver();
    KmtUnloadDriver();
}
