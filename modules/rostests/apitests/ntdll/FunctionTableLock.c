/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A lookup of generated code waits for a change of the function tables no longer when there are many of them
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "precomp.h"

#if defined(_M_AMD64)

#include <intrin.h>

#define TABLES 500
#define RANGE 0x10000
#define TRAP_FLAG 0x100

static DWORD (NTAPI *pAddGrowable)(PVOID *, PRUNTIME_FUNCTION, DWORD, DWORD, ULONG_PTR, ULONG_PTR);
static VOID (NTAPI *pDeleteGrowable)(PVOID);
static VOID (NTAPI *pGrow)(PVOID, DWORD);

static ULONG_PTR Base;
static RUNTIME_FUNCTION First[1], Entries[2], Shared[1];
static PVOID Tables[TABLES];
static HANDLE Go, Helper;
static volatile LONG Done = 1, Wrong, Stepping;
static ULONG Blocked, Lookups;

static PRUNTIME_FUNCTION Lookup(ULONG_PTR Address, PULONG64 ImageBase)
{
    *ImageBase = 0;
    return RtlLookupFunctionEntry(Address, ImageBase, NULL);
}

static DWORD WINAPI LookupThread(PVOID Parameter)
{
    ULONG64 ImageBase;

    UNREFERENCED_PARAMETER(Parameter);
    while (WaitForSingleObject(Go, INFINITE) == WAIT_OBJECT_0)
    {
        if (Lookup(Base + 0x150, &ImageBase) != First || ImageBase != Base)
            InterlockedIncrement(&Wrong);
        InterlockedExchange(&Done, 1);
    }
    return 0;
}

static BOOLEAN HelperWaitsForLock(void)
{
    SYSTEM_THREAD_INFORMATION Thread;
    ULONG Length;

    if (!NT_SUCCESS(NtQueryInformationThread(Helper, ThreadSystemThreadInformation, &Thread, sizeof(Thread), &Length)))
        return FALSE;
    return Thread.ThreadState == Waiting && Thread.WaitReason == WrAlertByThreadId;
}

/* After each instruction of the routine the other thread either finishes a lookup or waits for the lock */
static LONG CALLBACK StepHandler(PEXCEPTION_POINTERS Exception)
{
    if (Exception->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !Stepping)
        return EXCEPTION_CONTINUE_SEARCH;
    if (Stepping == 2)
    {
        Exception->ContextRecord->EFlags &= ~TRAP_FLAG;
        return EXCEPTION_CONTINUE_EXECUTION;
    }

    if (Done)
    {
        Done = 0;
        Lookups++;
        SetEvent(Go);
    }
    while (!Done)
    {
        if (HelperWaitsForLock())
        {
            if (!Done)
                Blocked++;
            break;
        }
        YieldProcessor();
    }
    Exception->ContextRecord->EFlags |= TRAP_FLAG;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void Begin(void)
{
    Blocked = Lookups = 0;
    Stepping = 1;
    __writeeflags(__readeflags() | TRAP_FLAG);
}

/* Going through the tables one by one takes more than two instructions for each */
static void End(const char *Name, ULONG Count, PULONG BlockedWithoutTables)
{
    Stepping = 2;
    YieldProcessor();
    YieldProcessor();
    Stepping = 0;
    while (!Done)
        SwitchToThread();
    trace("%s with %lu tables: %lu lookups, blocked after %lu instructions\n", Name, Count, Lookups, Blocked);
    ok(Lookups != 0, "%s with %lu tables: no lookup\n", Name, Count);
    if (Count == 0)
        *BlockedWithoutTables = Blocked;
    ok(Blocked <= *BlockedWithoutTables + 2 * Count, "%s with %lu tables: a lookup is blocked after %lu instructions, without tables after %lu\n",
       Name, Count, Blocked, *BlockedWithoutTables);
}

static void TestBlocking(ULONG Count)
{
    static ULONG AddGrowable, Grow, DeleteGrowable, Add;
    ULONG_PTR Range = Base + (TABLES + 1) * (ULONG_PTR)RANGE;
    PVOID Table = NULL;
    DWORD Status;
    BOOLEAN Result;

    Begin();
    Status = pAddGrowable(&Table, Entries, 1, 2, Range, Range + RANGE);
    End("RtlAddGrowableFunctionTable", Count, &AddGrowable);
    ok_hex(Status, STATUS_SUCCESS);
    Begin();
    pGrow(Table, 2);
    End("RtlGrowFunctionTable", Count, &Grow);
    Begin();
    pDeleteGrowable(Table);
    End("RtlDeleteGrowableFunctionTable", Count, &DeleteGrowable);
    Begin();
    Result = RtlAddFunctionTable(Shared, 1, Range);
    End("RtlAddFunctionTable", Count, &Add);
    ok(Result, "RtlAddFunctionTable failed\n");
    Result = RtlDeleteFunctionTable(Shared);
    ok(Result, "RtlDeleteFunctionTable failed\n");
}

static ULONG_PTR RangeOfTable(ULONG Index)
{
    return Base + (Index + 1) * (ULONG_PTR)RANGE;
}

/* 7 and 500 have no common divisor, so every table comes up once and not in the order of the addresses */
static ULONG Shuffled(ULONG Index)
{
    return (Index * 7) % TABLES;
}

static void CheckTables(ULONG FirstLeft, const char *When)
{
    ULONG Index, Bad = 0;
    ULONG64 ImageBase;

    for (Index = 0; Index < TABLES; Index++)
    {
        ULONG_PTR Range = RangeOfTable(Shuffled(Index));
        PRUNTIME_FUNCTION Found = Lookup(Range + 0x150, &ImageBase);

        if (Index >= FirstLeft ? (Found != Entries || ImageBase != Range) : (Found != NULL))
            Bad++;
    }
    ok(Bad == 0, "%s: %lu of %u lookups are wrong\n", When, Bad, TABLES);
}

static void TestConflicts(void)
{
    ULONG_PTR Range = RangeOfTable(TABLES / 2);
    PVOID Table = (PVOID)0x55;

    ok_hex(pAddGrowable(&Table, Entries, 1, 2, Range, Range + RANGE), STATUS_CONFLICTING_ADDRESSES);
    ok_hex(pAddGrowable(&Table, Entries, 1, 2, Range + RANGE - 1, Range + RANGE), STATUS_CONFLICTING_ADDRESSES);
    ok_hex(pAddGrowable(&Table, Entries, 1, 2, Range, Range + 1), STATUS_CONFLICTING_ADDRESSES);
    ok_hex(pAddGrowable(&Table, Entries, 1, 2, Base, Base + TABLES * (ULONG_PTR)RANGE), STATUS_CONFLICTING_ADDRESSES);
    ok_ptr(Table, (PVOID)0x55);
}

/* Of two tables with the same entries the one added first is removed first */
static void TestSameEntries(void)
{
    ULONG_PTR Range = RangeOfTable(TABLES);
    ULONG64 ImageBase;

    ok(RtlAddFunctionTable(Shared, 1, Range + RANGE), "RtlAddFunctionTable failed\n");
    ok(RtlAddFunctionTable(Shared, 1, Range), "RtlAddFunctionTable failed\n");
    ok(RtlAddFunctionTable(Shared, 1, Range + 2 * RANGE), "RtlAddFunctionTable failed\n");

    ok(RtlDeleteFunctionTable(Shared), "RtlDeleteFunctionTable failed\n");
    ok_ptr(Lookup(Range + RANGE + 0x150, &ImageBase), NULL);
    ok_ptr(Lookup(Range + 0x150, &ImageBase), Shared);
    ok_ptr(Lookup(Range + 2 * RANGE + 0x150, &ImageBase), Shared);

    ok(RtlDeleteFunctionTable(Shared), "RtlDeleteFunctionTable failed\n");
    ok_ptr(Lookup(Range + 0x150, &ImageBase), NULL);
    ok_ptr(Lookup(Range + 2 * RANGE + 0x150, &ImageBase), Shared);

    ok(RtlDeleteFunctionTable(Shared), "RtlDeleteFunctionTable failed\n");
    ok_ptr(Lookup(Range + 2 * RANGE + 0x150, &ImageBase), NULL);
    ok(!RtlDeleteFunctionTable(Shared), "RtlDeleteFunctionTable found a fourth table\n");
}

static void SetEntry(PRUNTIME_FUNCTION Entry, ULONG Begin)
{
    Entry->BeginAddress = Begin;
    Entry->EndAddress = Begin + 0x100;
    Entry->UnwindData = 0;
}

START_TEST(FunctionTableLock)
{
    HMODULE Module = GetModuleHandleW(L"ntdll.dll");
    PVOID Handler, FirstTable = NULL;
    ULONG Index, Failed = 0;

    pAddGrowable = (PVOID)GetProcAddress(Module, "RtlAddGrowableFunctionTable");
    pDeleteGrowable = (PVOID)GetProcAddress(Module, "RtlDeleteGrowableFunctionTable");
    pGrow = (PVOID)GetProcAddress(Module, "RtlGrowFunctionTable");
    SetEntry(First, 0x100);
    SetEntry(&Entries[0], 0x100);
    SetEntry(&Entries[1], 0x300);
    SetEntry(Shared, 0x100);

    Base = (ULONG_PTR)VirtualAlloc(NULL, (TABLES + 4) * (SIZE_T)RANGE, MEM_RESERVE, PAGE_NOACCESS);
    Go = CreateEventW(NULL, FALSE, FALSE, NULL);
    Helper = CreateThread(NULL, 0, LookupThread, NULL, 0, NULL);
    ok(Base != 0 && Go != NULL && Helper != NULL, "no memory, event or thread\n");
    if (Base == 0 || Go == NULL || Helper == NULL)
        return;
    ok_hex(pAddGrowable(&FirstTable, First, 1, 1, Base, Base + RANGE), STATUS_SUCCESS);

    Handler = AddVectoredExceptionHandler(1, StepHandler);
    TestBlocking(0);
    for (Index = 0; Index < TABLES; Index++)
    {
        ULONG_PTR Range = RangeOfTable(Shuffled(Index));

        if (pAddGrowable(&Tables[Index], Entries, 1, 2, Range, Range + RANGE) != STATUS_SUCCESS)
            Failed++;
    }
    ok(Failed == 0, "%lu tables were not added\n", Failed);
    TestBlocking(TABLES);
    RemoveVectoredExceptionHandler(Handler);
    ok(Wrong == 0, "%ld lookups of the other thread are wrong\n", Wrong);

    CheckTables(0, "all tables added");
    TestConflicts();
    TestSameEntries();
    for (Index = 0; Index < TABLES / 2; Index++)
        pDeleteGrowable(Tables[Index]);
    CheckTables(TABLES / 2, "half of the tables removed");
    for (; Index < TABLES; Index++)
        pDeleteGrowable(Tables[Index]);
    CheckTables(TABLES, "all tables removed");

    pDeleteGrowable(FirstTable);
    TerminateThread(Helper, 0);
    WaitForSingleObject(Helper, INFINITE);
    CloseHandle(Helper);
    CloseHandle(Go);
    VirtualFree((PVOID)Base, 0, MEM_RELEASE);
}

#else

START_TEST(FunctionTableLock)
{
    skip("The test steps through amd64 code\n");
}

#endif
