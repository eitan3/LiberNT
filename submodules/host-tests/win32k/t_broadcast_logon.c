/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A message for one logon reaches the windows of its processes, also when the logon of another process cannot be read
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include "subsystems/win/win32k/user32/message.c"
#include <hostwine.h>

LONG WINAPI CsrBroadcastSystemMessageExW(DWORD Flags, LPDWORD Recipients, UINT Message, WPARAM wParam, LPARAM lParam, PBSMINFO Info);

#define MARK 0xC123

/* Two windows of a process, then one each of another logon, of a process that cannot be opened, of one without a token, of one
   whose token does not tell, and of the first logon again */
static const struct { DWORD Process; LUID Logon; BOOL Opens, HasToken, Tells; } Windows[] =
{
    { 4, { 0x3e7, 1 }, TRUE, TRUE, TRUE },
    { 4, { 0x3e7, 1 }, TRUE, TRUE, TRUE },
    { 8, { 0x3e7, 2 }, TRUE, TRUE, TRUE },
    { 12, { 0x3e7, 1 }, FALSE, TRUE, TRUE },
    { 16, { 0x3e7, 1 }, TRUE, FALSE, TRUE },
    { 20, { 0x3e7, 1 }, TRUE, TRUE, FALSE },
    { 24, { 0x3e7, 1 }, TRUE, TRUE, TRUE },
};

static ULONG Got[ARRAYSIZE(Windows)];
static LONG Handles;

BOOL WINAPI EnumWindows(WNDENUMPROC Function, LPARAM Param)
{
    ULONG Index;

    for (Index = 0; Index < ARRAYSIZE(Windows) && Function((HWND)(ULONG_PTR)(Index + 1), Param); Index++);
    return TRUE;
}

DWORD WINAPI GetWindowThreadProcessId(HWND Window, LPDWORD Process)
{
    *Process = Windows[(ULONG_PTR)Window - 1].Process;
    return 1;
}

static ULONG Find(DWORD Process)
{
    ULONG Index;

    for (Index = 0; Index < ARRAYSIZE(Windows) && Windows[Index].Process != Process; Index++);
    HOST_CHECK(Index < ARRAYSIZE(Windows));
    return Index;
}

HANDLE WINAPI OpenProcess(DWORD Access, BOOL Inherit, DWORD Process)
{
    HOST_CHECK(!Inherit);
    if (!Windows[Find(Process)].Opens)
        return NULL;
    Handles++;
    return ULongToHandle(0x1000 + Find(Process));
}

BOOL WINAPI OpenProcessToken(HANDLE Process, DWORD Access, PHANDLE Token)
{
    ULONG Index = HandleToULong(Process) - 0x1000;

    HOST_CHECK(Access == TOKEN_QUERY && Index < ARRAYSIZE(Windows));
    if (!Windows[Index].HasToken)
        return FALSE;
    Handles++;
    *Token = ULongToHandle(0x2000 + Index);
    return TRUE;
}

BOOL WINAPI GetTokenInformation(HANDLE Token, TOKEN_INFORMATION_CLASS Class, LPVOID Buffer, DWORD Length, PDWORD Returned)
{
    ULONG Index = HandleToULong(Token) - 0x2000;

    HOST_CHECK(Class == TokenStatistics && Length == sizeof(TOKEN_STATISTICS) && Index < ARRAYSIZE(Windows));
    if (!Windows[Index].Tells)
        return FALSE;
    memset(Buffer, 0, Length);
    ((PTOKEN_STATISTICS)Buffer)->AuthenticationId = Windows[Index].Logon;
    *Returned = Length;
    return TRUE;
}

BOOLEAN NTAPI RtlEqualLuid(const LUID *First, const LUID *Second)
{
    return First->LowPart == Second->LowPart && First->HighPart == Second->HighPart;
}

BOOL WINAPI CloseHandle(HANDLE Handle)
{
    HOST_CHECK(Handle != NULL);
    Handles--;
    return TRUE;
}

LRESULT WINAPI NtUserMessageCall(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam, void *Result, DWORD Type, BOOL Ansi)
{
    HOST_CHECK(Message == MARK);
    Got[(ULONG_PTR)Window - 1]++;
    return TRUE;
}

static void Broadcast(BOOL Csr, DWORD Flags, PBSMINFO Info, ULONG Expected)
{
    DWORD Recipients = BSM_APPLICATIONS;
    ULONG Index;
    LONG Result;

    memset(Got, 0, sizeof(Got));
    if (Csr)
        Result = CsrBroadcastSystemMessageExW(Flags, &Recipients, MARK, 0, 0, Info);
    else
        Result = BroadcastSystemMessageExW(Flags, &Recipients, MARK, 0, 0, Info);
    HOST_CHECK_MSG(Result == 1, "csr %d, flags 0x%lx: %ld", Csr, (unsigned long)Flags, (long)Result);
    for (Index = 0; Index < ARRAYSIZE(Windows); Index++)
    {
        HOST_CHECK_MSG(Got[Index] == ((Expected >> Index) & 1), "csr %d, flags 0x%lx: window %lu got %lu messages", Csr,
                       (unsigned long)Flags, (unsigned long)Index, (unsigned long)Got[Index]);
    }
    HOST_CHECK(Handles == 0);
}

int main(void)
{
    BSMINFO Info = { sizeof(Info) };
    BOOL Csr;

    for (Csr = FALSE; Csr <= TRUE; Csr++)
    {
        Info.luid = Windows[0].Logon;
        Broadcast(Csr, 0, NULL, 0x7f);
        Broadcast(Csr, 0, &Info, 0x7f);
        Broadcast(Csr, BSF_LUID, &Info, 0x43);
        Info.luid = Windows[2].Logon;
        Broadcast(Csr, BSF_LUID, &Info, 0x04);
        Info.luid.HighPart = 3;
        Broadcast(Csr, BSF_LUID, &Info, 0);
    }
    return HOST_CHECK_DONE();
}
