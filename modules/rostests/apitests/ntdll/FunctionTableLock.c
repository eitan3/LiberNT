/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Count the instructions of the function table routines that block a lookup (unfinished)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <windows.h>
#include <stdio.h>
#include <intrin.h>
typedef struct { LARGE_INTEGER K, U, C; ULONG WaitTime; PVOID Start; HANDLE P, T; LONG Pri, Base; ULONG Sw, State, Reason; } STI;
typedef LONG (NTAPI *QIT)(HANDLE, int, PVOID, ULONG, PULONG);
typedef DWORD (NTAPI *ADDG)(PVOID *, PRUNTIME_FUNCTION, DWORD, DWORD, ULONG_PTR, ULONG_PTR);
typedef VOID (NTAPI *DELG)(PVOID); typedef VOID (NTAPI *GROW)(PVOID, DWORD);
static QIT pQ; static ADDG pAdd; static DELG pDel; static GROW pGrow;
static HANDLE Go, Helper; static volatile LONG Done = 1, Wrong; static ULONG64 Probe; static PRUNTIME_FUNCTION Want;
static volatile LONG Stepping; static LONG Steps, Blocked, Runs, Worst; static int Cur;
static DWORD WINAPI HelperMain(PVOID p)
{
    for (;;) { DWORD64 b; PRUNTIME_FUNCTION f; WaitForSingleObject(Go, INFINITE); f = RtlLookupFunctionEntry(Probe, &b, NULL); if (f != Want) InterlockedIncrement(&Wrong); InterlockedExchange(&Done, 1); }
}
static LONG CALLBACK Step(PEXCEPTION_POINTERS e)
{
    STI s; ULONG n;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !Stepping) return EXCEPTION_CONTINUE_SEARCH;
    Steps++;
    if (Done) { Done = 0; Runs++; SetEvent(Go); }
    for (;;)
    {
        if (Done) { Cur = 0; break; }
        if (pQ(Helper, 40, &s, sizeof(s), &n) < 0) { printf("query failed\n"); ExitProcess(3); }
        if (Done) { Cur = 0; break; }
        if (s.State == 5 && s.Reason == 37) { Blocked++; if (++Cur > Worst) Worst = Cur; break; }
        YieldProcessor();
    }
    e->ContextRecord->EFlags |= 0x100;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void Begin(void) { Steps = Blocked = Runs = Worst = 0; Cur = 0; Stepping = 1; __writeeflags(__readeflags() | 0x100); }
static void End(const char *w, int n) { __writeeflags(__readeflags() & ~0x100ull); Stepping = 0; while (!Done) SwitchToThread(); printf("%-24s tables %5d: %6ld instructions, lookup blocked during %6ld, lookups %ld, wrong %ld\n", w, n, Steps, Blocked, Runs, Wrong); fflush(stdout); }
int main(void)
{
    HMODULE h = GetModuleHandleA("ntdll"); int counts[] = {0, 10, 100, 1000}, i, k, have = 0; static RUNTIME_FUNCTION f[2], g[2]; static PVOID t[2000]; PVOID x, y; char *m;
    pQ = (QIT)GetProcAddress(h, "NtQueryInformationThread"); pAdd = (ADDG)GetProcAddress(h, "RtlAddGrowableFunctionTable"); pDel = (DELG)GetProcAddress(h, "RtlDeleteGrowableFunctionTable"); pGrow = (GROW)GetProcAddress(h, "RtlGrowFunctionTable");
    m = VirtualAlloc(NULL, 0x10000 * 1100, MEM_RESERVE, PAGE_NOACCESS);
    f[0].BeginAddress = 0x100; f[0].EndAddress = 0x200; f[0].UnwindData = 0; g[0] = f[0]; g[1] = f[0]; g[1].BeginAddress = 0x300; g[1].EndAddress = 0x400;
    i = pAdd(&x, f, 1, 1, (ULONG_PTR)m, (ULONG_PTR)m + 0x10000); if (i) { printf("add %x\n", i); return 1; }
    Probe = (ULONG64)m + 0x150; Want = f; Go = CreateEventA(NULL, FALSE, FALSE, NULL); Helper = CreateThread(NULL, 0, HelperMain, NULL, 0, NULL);
    AddVectoredExceptionHandler(1, Step);
    for (k = 0; k < 4; k++)
    {
        ULONG_PTR b;
        for (; have < counts[k]; have++) { b = (ULONG_PTR)m + 0x10000 * (have + 2); pAdd(&t[have], g, 1, 2, b, b + 0x10000); }
        b = (ULONG_PTR)m + 0x10000;
        Begin(); pAdd(&y, g, 1, 2, b, b + 0x10000); End("add growable", have);
        Begin(); pGrow(y, 2); End("grow", have);
        Begin(); pDel(y); End("delete growable", have);
        Begin(); RtlAddFunctionTable(g, 1, b); End("add table", have);
        Begin(); RtlDeleteFunctionTable(g); End("delete table", have);
    }
    printf("FTL DONE\n"); fflush(stdout); ExitProcess(0);
}
