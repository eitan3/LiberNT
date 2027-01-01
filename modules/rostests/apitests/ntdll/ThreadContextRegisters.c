/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests that the registers of a stopped thread are read and set as they are, however it was stopped
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "precomp.h"

#define MODE_SPIN 0
#define MODE_WAIT 1
#define MODE_BREAK 2

#define READ_ROUNDS 50
#define CHECKED_FLAGS 0x8D5

#ifdef _M_AMD64
#define GPR_COUNT 16
#define XMM_COUNT 16
#define PRESERVED_GPRS 0xF0E8
#define PRESERVED_XMMS 0xFFC0
#define CONTEXT_WANTED CONTEXT_FULL
#define CONTEXT_PC(Context) ((Context)->Rip)
static const char *const GprNames[] = { "rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15" };
#else
#define GPR_COUNT 8
#define XMM_COUNT 8
#define PRESERVED_GPRS 0xE8
#define PRESERVED_XMMS 0
#define CONTEXT_WANTED (CONTEXT_FULL | CONTEXT_EXTENDED_REGISTERS)
#define CONTEXT_PC(Context) ((Context)->Eip)
static const char *const GprNames[] = { "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi" };
#endif

#define ALL_GPRS ((1u << GPR_COUNT) - 1)
#define ALL_XMMS ((1u << XMM_COUNT) - 1)
#define STACK_GPR (1u << 4)

/* The assembly code has the offsets of this structure */
typedef struct DECLSPEC_ALIGN(16) _REGISTERS
{
    ULONG_PTR Gpr[GPR_COUNT];
    ULONG_PTR Flags;
    M128A DECLSPEC_ALIGN(16) Xmm[XMM_COUNT];
} REGISTERS;

C_ASSERT(FIELD_OFFSET(REGISTERS, Flags) == GPR_COUNT * sizeof(ULONG_PTR));
C_ASSERT(FIELD_OFFSET(REGISTERS, Xmm) == GPR_COUNT * sizeof(ULONG_PTR) + 16);

typedef struct _DIFFERENCES
{
    ULONG Gprs, Xmms, Flags;
    REGISTERS Seen;
} DIFFERENCES;

REGISTERS TcrIn, TcrOut;
ULONG_PTR TcrStack;
HANDLE TcrEvent;
PVOID TcrWait;

VOID __cdecl TcrRun(ULONG Mode);
extern UCHAR TcrSpin[], TcrSpinExit[], TcrBreak[];

static VOID Fill(REGISTERS *Registers, ULONG Seed)
{
    ULONG Index;

    for (Index = 0; Index < GPR_COUNT; Index++)
        Registers->Gpr[Index] = (ULONG_PTR)0x0101010101010101ULL * (Seed + Index);
    Registers->Flags = (Seed & 1) ? 0xA43 : 0x296;
    for (Index = 0; Index < XMM_COUNT; Index++)
    {
        Registers->Xmm[Index].Low = 0x1000000000000000ULL * (Index & 7) + Seed;
        Registers->Xmm[Index].High = 0x0000000100000000LL * Index + Seed;
    }
}

static VOID FromContext(const CONTEXT *Context, REGISTERS *Registers)
{
#ifdef _M_AMD64
    memcpy(Registers->Gpr, &Context->Rax, sizeof(Registers->Gpr));
    memcpy(Registers->Xmm, &Context->Xmm0, sizeof(Registers->Xmm));
#else
    Registers->Gpr[0] = Context->Eax;
    Registers->Gpr[1] = Context->Ecx;
    Registers->Gpr[2] = Context->Edx;
    Registers->Gpr[3] = Context->Ebx;
    Registers->Gpr[4] = Context->Esp;
    Registers->Gpr[5] = Context->Ebp;
    Registers->Gpr[6] = Context->Esi;
    Registers->Gpr[7] = Context->Edi;
    memcpy(Registers->Xmm, &Context->ExtendedRegisters[160], sizeof(Registers->Xmm));
#endif
    Registers->Flags = Context->EFlags;
}

/* The stack pointer stays as it is */
static VOID ToContext(const REGISTERS *Registers, CONTEXT *Context)
{
#ifdef _M_AMD64
    ULONG64 Stack = Context->Rsp;

    memcpy(&Context->Rax, Registers->Gpr, sizeof(Registers->Gpr));
    Context->Rsp = Stack;
    memcpy(&Context->Xmm0, Registers->Xmm, sizeof(Registers->Xmm));
#else
    Context->Eax = Registers->Gpr[0];
    Context->Ecx = Registers->Gpr[1];
    Context->Edx = Registers->Gpr[2];
    Context->Ebx = Registers->Gpr[3];
    Context->Ebp = Registers->Gpr[5];
    Context->Esi = Registers->Gpr[6];
    Context->Edi = Registers->Gpr[7];
    memcpy(&Context->ExtendedRegisters[160], Registers->Xmm, sizeof(Registers->Xmm));
#endif
    Context->EFlags = (Context->EFlags & ~CHECKED_FLAGS) | (ULONG)(Registers->Flags & CHECKED_FLAGS);
}

static VOID Compare(DIFFERENCES *Differences, const REGISTERS *Seen, const REGISTERS *Expected)
{
    ULONG Index;

    for (Index = 0; Index < GPR_COUNT; Index++)
    {
        if (Seen->Gpr[Index] != Expected->Gpr[Index] && !(Differences->Gprs & (1u << Index)))
        {
            Differences->Gprs |= 1u << Index;
            Differences->Seen.Gpr[Index] = Seen->Gpr[Index];
        }
    }
    for (Index = 0; Index < XMM_COUNT; Index++)
    {
        if (memcmp(&Seen->Xmm[Index], &Expected->Xmm[Index], sizeof(M128A)))
            Differences->Xmms |= 1u << Index;
    }
    Differences->Flags |= (ULONG)(Seen->Flags ^ Expected->Flags) & CHECKED_FLAGS;
}

static VOID Report(const char *What, const DIFFERENCES *Differences, const REGISTERS *Expected, ULONG Gprs, ULONG Xmms, BOOL Flags)
{
    ULONG Index;

    for (Index = 0; Index < GPR_COUNT; Index++)
    {
        if (Gprs & (1u << Index))
            ok(!(Differences->Gprs & (1u << Index)), "%s: %s is %p, expected %p\n", What, GprNames[Index],
               (PVOID)Differences->Seen.Gpr[Index], (PVOID)Expected->Gpr[Index]);
    }
    if (Xmms)
        ok(!(Differences->Xmms & Xmms), "%s: wrong vector registers 0x%lx\n", What, Differences->Xmms & Xmms);
    if (Flags)
        ok(!Differences->Flags, "%s: wrong flags 0x%lx\n", What, Differences->Flags);
}

typedef enum _PLACE
{
    InThread,
    InApc,
    InException
} PLACE;

typedef struct _WORKER
{
    ULONG Mode;
    PLACE Place;
} WORKER;

static VOID NTAPI WorkerApc(ULONG_PTR Mode)
{
    TcrRun((ULONG)Mode);
}

static ULONG ExceptionMode;

static LONG CALLBACK WorkerHandler(PEXCEPTION_POINTERS Pointers)
{
    if (Pointers->ExceptionRecord->ExceptionCode != 0xE0001234)
        return EXCEPTION_CONTINUE_SEARCH;
    TcrRun(ExceptionMode);
    return EXCEPTION_CONTINUE_EXECUTION;
}

static DWORD WINAPI WorkerThread(PVOID Parameter)
{
    WORKER *Worker = Parameter;
    PVOID Handler;

    switch (Worker->Place)
    {
        case InThread:
            TcrRun(Worker->Mode);
            break;
        case InApc:
            QueueUserAPC(WorkerApc, GetCurrentThread(), Worker->Mode);
            SleepEx(0, TRUE);
            break;
        case InException:
            ExceptionMode = Worker->Mode;
            Handler = AddVectoredExceptionHandler(1, WorkerHandler);
            RaiseException(0xE0001234, 0, 0, NULL);
            RemoveVectoredExceptionHandler(Handler);
            break;
    }
    return 77;
}

static BOOL IsInPlace(const CONTEXT *Context, ULONG Mode)
{
    ULONG_PTR Base = (ULONG_PTR)GetModuleHandleW(NULL), Pc = CONTEXT_PC(Context);

    if (Mode == MODE_SPIN)
        return Pc == (ULONG_PTR)TcrSpin;
    /* Waiting: inside ntdll and called from the test, so the preserved registers have their values */
    return (Pc < Base || Pc >= Base + RtlImageNtHeader((PVOID)Base)->OptionalHeader.SizeOfImage) &&
#ifdef _M_AMD64
           Context->Rbx == TcrIn.Gpr[3] && Context->R15 == TcrIn.Gpr[15];
#else
           Context->Ebx == TcrIn.Gpr[3] && Context->Edi == TcrIn.Gpr[7];
#endif
}

/* Returns with the thread suspended in the code that has the known registers */
static BOOL StopInPlace(HANDLE Thread, ULONG Mode, CONTEXT *Context)
{
    for (;;)
    {
        Sleep(1);
        if (SuspendThread(Thread) == (DWORD)-1)
            return FALSE;
        memset(Context, 0, sizeof(*Context));
        Context->ContextFlags = CONTEXT_WANTED;
        if (!GetThreadContext(Thread, Context))
            return FALSE;
        if (IsInPlace(Context, Mode))
            return TRUE;
        if (WaitForSingleObject(Thread, 0) != WAIT_TIMEOUT)
            return FALSE;
        ResumeThread(Thread);
    }
}

static VOID TestStopped(const char *Name, PLACE Place, ULONG Mode, DWORD_PTR WorkerCpu, DWORD_PTR OwnCpu, ULONG SetFlags)
{
    ULONG Gprs = Mode == MODE_WAIT ? PRESERVED_GPRS : ALL_GPRS, Xmms = Mode == MODE_WAIT ? PRESERVED_XMMS : ALL_XMMS;
    BOOL Flags = Mode != MODE_WAIT, Stopped;
    int OldPriority = GetThreadPriority(GetCurrentThread());
    WORKER Worker = { Mode, Place };
    DIFFERENCES Differences;
    REGISTERS Seen, Wanted;
    DWORD_PTR OldCpu;
    CONTEXT Context;
    HANDLE Thread;
    ULONG Round;
    DWORD Code;
    char What[128];

    Fill(&TcrIn, 0x21);
#ifdef _M_AMD64
    if (Mode == MODE_WAIT)
    {
        TcrIn.Gpr[1] = (ULONG_PTR)TcrEvent;
        TcrIn.Gpr[2] = FALSE;
        TcrIn.Gpr[8] = 0;
    }
#endif
    memset(&TcrOut, 0, sizeof(TcrOut));
    ResetEvent(TcrEvent);

    OldCpu = SetThreadAffinityMask(GetCurrentThread(), OwnCpu);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    Thread = CreateThread(NULL, 0, WorkerThread, &Worker, CREATE_SUSPENDED, NULL);
    ok(Thread != NULL, "%s: CreateThread failed: %lu\n", Name, GetLastError());
    if (!Thread)
        goto Restore;
    SetThreadAffinityMask(Thread, WorkerCpu);
    ResumeThread(Thread);

    memset(&Differences, 0, sizeof(Differences));
    Wanted = TcrIn;
    for (Round = 0; Round < READ_ROUNDS; Round++)
    {
        Stopped = StopInPlace(Thread, Mode, &Context);
        if (!Stopped)
            break;
        Wanted.Gpr[4] = Mode == MODE_SPIN ? TcrStack : 0;
        FromContext(&Context, &Seen);
        Compare(&Differences, &Seen, &Wanted);
        if (Round + 1 < READ_ROUNDS)
            ResumeThread(Thread);
    }
    ok(Round == READ_ROUNDS, "%s: the thread was not stopped in round %lu\n", Name, Round);
    sprintf(What, "%s, read", Name);
    Report(What, &Differences, &Wanted, Gprs, Xmms, Flags);
    if (Round != READ_ROUNDS || (Differences.Gprs & Gprs) || (Differences.Xmms & Xmms))
    {
        skip("%s: nothing is set in a thread whose registers are read wrongly\n", Name);
        TerminateThread(Thread, 0);
        ResumeThread(Thread);
        WaitForSingleObject(Thread, INFINITE);
        CloseHandle(Thread);
        goto Restore;
    }

    if (SetFlags == CONTEXT_WANTED)
        Fill(&Wanted, 0x62);
    ToContext(&Wanted, &Context);
    if (Mode == MODE_SPIN)
        CONTEXT_PC(&Context) = (ULONG_PTR)TcrSpinExit;
    if (SetFlags != CONTEXT_WANTED)
    {
        /* Only the named part may be taken */
        REGISTERS Other;
        ULONG OldFlags = Context.EFlags;

        Fill(&Other, 0x73);
        ToContext(&Other, &Context);
#ifdef _M_IX86
        Context.Ebp = Wanted.Gpr[5];
#endif
        Context.EFlags = OldFlags;
    }
    Context.ContextFlags = SetFlags;
    ok(SetThreadContext(Thread, &Context), "%s: SetThreadContext failed: %lu\n", Name, GetLastError());

    memset(&Context, 0, sizeof(Context));
    Context.ContextFlags = CONTEXT_WANTED;
    ok(GetThreadContext(Thread, &Context), "%s: GetThreadContext failed: %lu\n", Name, GetLastError());
    FromContext(&Context, &Seen);
    memset(&Differences, 0, sizeof(Differences));
    if (Mode == MODE_SPIN)
        Wanted.Gpr[4] = TcrStack;
    Compare(&Differences, &Seen, &Wanted);
    sprintf(What, "%s, read after set", Name);
    Report(What, &Differences, &Wanted, Gprs, Xmms, Flags);

    SetEvent(TcrEvent);
    ResumeThread(Thread);
    WaitForSingleObject(Thread, INFINITE);
    ok(GetExitCodeThread(Thread, &Code) && Code == 77, "%s: the thread ended with %lu\n", Name, Code);
    CloseHandle(Thread);
    memset(&Differences, 0, sizeof(Differences));
    Compare(&Differences, &TcrOut, &Wanted);
    sprintf(What, "%s, in the thread", Name);
    Report(What, &Differences, &Wanted, Gprs, Xmms, Flags);

Restore:
    SetThreadPriority(GetCurrentThread(), OldPriority);
    SetThreadAffinityMask(GetCurrentThread(), OldCpu);
}

/* The exit code tells which registers did not arrive */
static VOID RunChild(VOID)
{
    DIFFERENCES Differences;
    REGISTERS Wanted;

    Fill(&TcrIn, 0x21);
    TcrRun(MODE_BREAK);
    Fill(&Wanted, 0x62);
    memset(&Differences, 0, sizeof(Differences));
    Compare(&Differences, &TcrOut, &Wanted);
    ExitProcess((Differences.Gprs & ALL_GPRS & ~STACK_GPR) | (Differences.Xmms ? 0x10000 : 0) | (Differences.Flags ? 0x20000 : 0));
}

static VOID TestDebugged(const char *Name, PSTR Program)
{
    BOOL Running = TRUE, Seen = FALSE;
    STARTUPINFOA Startup = { sizeof(Startup) };
    PROCESS_INFORMATION Process;
    DIFFERENCES Differences;
    ULONG_PTR ChildBase = 0;
    REGISTERS Registers, Wanted;
    DEBUG_EVENT Event;
    CONTEXT Context;
    DWORD Status;
    char Command[MAX_PATH + 64];

    sprintf(Command, "\"%s\" ThreadContextRegisters child", Program);
    ok(CreateProcessA(NULL, Command, NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &Startup, &Process),
       "%s: CreateProcess failed: %lu\n", Name, GetLastError());
    while (Running && WaitForDebugEvent(&Event, INFINITE))
    {
        Status = DBG_CONTINUE;
        switch (Event.dwDebugEventCode)
        {
            case CREATE_PROCESS_DEBUG_EVENT:
                ChildBase = (ULONG_PTR)Event.u.CreateProcessInfo.lpBaseOfImage;
                CloseHandle(Event.u.CreateProcessInfo.hFile);
                break;
            case LOAD_DLL_DEBUG_EVENT:
                CloseHandle(Event.u.LoadDll.hFile);
                break;
            case EXIT_PROCESS_DEBUG_EVENT:
                ok(Event.u.ExitProcess.dwExitCode == 0, "%s: registers 0x%lx did not arrive\n", Name, Event.u.ExitProcess.dwExitCode);
                Running = FALSE;
                break;
            case EXCEPTION_DEBUG_EVENT:
                if ((ULONG_PTR)Event.u.Exception.ExceptionRecord.ExceptionAddress - ChildBase !=
                    (ULONG_PTR)TcrBreak - (ULONG_PTR)GetModuleHandleW(NULL))
                {
                    if (Event.u.Exception.ExceptionRecord.ExceptionCode != EXCEPTION_BREAKPOINT)
                        Status = DBG_EXCEPTION_NOT_HANDLED;
                    break;
                }
                Seen = TRUE;
                memset(&Context, 0, sizeof(Context));
                Context.ContextFlags = CONTEXT_WANTED;
                ok(GetThreadContext(Process.hThread, &Context), "%s: GetThreadContext failed: %lu\n", Name, GetLastError());
                FromContext(&Context, &Registers);
                Fill(&Wanted, 0x21);
                memset(&Differences, 0, sizeof(Differences));
                Compare(&Differences, &Registers, &Wanted);
                Report(Name, &Differences, &Wanted, ALL_GPRS & ~STACK_GPR, ALL_XMMS, TRUE);
                if ((Differences.Gprs & ~STACK_GPR) || Differences.Xmms)
                {
                    skip("%s: nothing is set in a thread whose registers are read wrongly\n", Name);
                    TerminateProcess(Process.hProcess, 0);
                    break;
                }
                Fill(&Wanted, 0x62);
                ToContext(&Wanted, &Context);
                Context.ContextFlags = CONTEXT_WANTED;
                ok(SetThreadContext(Process.hThread, &Context), "%s: SetThreadContext failed: %lu\n", Name, GetLastError());
                break;
        }
        ContinueDebugEvent(Event.dwProcessId, Event.dwThreadId, Status);
    }
    ok(Seen, "%s: the breakpoint was not reported\n", Name);
    CloseHandle(Process.hThread);
    CloseHandle(Process.hProcess);
}

START_TEST(ThreadContextRegisters)
{
    DWORD_PTR ProcessMask, SystemMask, First, Second;
    char **Arguments;
    int Count = winetest_get_mainargs(&Arguments);

    if (Count > 2 && !strcmp(Arguments[2], "child"))
        RunChild();

    TcrWait = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtWaitForSingleObject");
    TcrEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    ok(TcrWait != NULL && TcrEvent != NULL, "no event to wait for\n");
    ok(GetProcessAffinityMask(GetCurrentProcess(), &ProcessMask, &SystemMask), "GetProcessAffinityMask failed: %lu\n", GetLastError());
    First = ProcessMask & (0 - ProcessMask);
    Second = (ProcessMask & ~First) & (0 - (ProcessMask & ~First));

    TestStopped("same processor", InThread, MODE_SPIN, First, First, CONTEXT_WANTED);
    TestStopped("same processor, control only", InThread, MODE_SPIN, First, First, CONTEXT_CONTROL);
    TestStopped("same processor, APC", InApc, MODE_SPIN, First, First, CONTEXT_WANTED);
    TestStopped("same processor, exception handler", InException, MODE_SPIN, First, First, CONTEXT_WANTED);
    TestStopped("same processor, waiting", InThread, MODE_WAIT, First, First, CONTEXT_WANTED);
    if (Second)
    {
        TestStopped("other processor", InThread, MODE_SPIN, Second, First, CONTEXT_WANTED);
        TestStopped("other processor, control only", InThread, MODE_SPIN, Second, First, CONTEXT_CONTROL);
        TestStopped("other processor, APC", InApc, MODE_SPIN, Second, First, CONTEXT_WANTED);
        TestStopped("other processor, exception handler", InException, MODE_SPIN, Second, First, CONTEXT_WANTED);
        TestStopped("other processor, waiting", InThread, MODE_WAIT, Second, First, CONTEXT_WANTED);
        TestStopped("other processor, waiting in an APC", InApc, MODE_WAIT, Second, First, CONTEXT_WANTED);
    }
    else
    {
        skip("only one processor\n");
    }
    TestDebugged("breakpoint", Arguments[0]);
    CloseHandle(TcrEvent);
}
