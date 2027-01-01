/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Threads that run at once, or only when the test lets a silent server answer
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

#define HOST_EVENT 0x1000
#define HOST_THREAD ((HANDLE)0x2000)

struct HOST_THREAD_END {};

static BOOL HostServerSilent;
static UINT HostLateThreads, HostEvents, HostOpenEvents, HostOpenHandles;
static struct { LPTHREAD_START_ROUTINE Start; LPVOID Parameter; } HostLate[8];
static BOOL HostEventSet[256];

static void HostRunThread(LPTHREAD_START_ROUTINE Start, LPVOID Parameter)
{
    try
    {
        Start(Parameter);
    }
    catch (HOST_THREAD_END)
    {
    }
}
static void HostServerAnswers()
{
    HostServerSilent = FALSE;
    for (UINT i = 0; i < HostLateThreads; i++)
        HostRunThread(HostLate[i].Start, HostLate[i].Parameter);
    HostLateThreads = 0;
}
WINBASEAPI HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE Start, LPVOID Parameter, DWORD, LPDWORD)
{
    if (!HostServerSilent)
    {
        HostRunThread(Start, Parameter);
        return HOST_THREAD;
    }
    HOST_CHECK(HostLateThreads < _countof(HostLate));
    HostLate[HostLateThreads].Start = Start;
    HostLate[HostLateThreads++].Parameter = Parameter;
    return HOST_THREAD;
}
BOOL WINAPI SHCreateThread(LPTHREAD_START_ROUTINE Start, void *Parameter, DWORD, LPTHREAD_START_ROUTINE)
{
    return CreateThread(NULL, 0, Start, Parameter, 0, NULL) != NULL;
}
WINBASEAPI VOID WINAPI FreeLibraryAndExitThread(HMODULE, DWORD) { throw HOST_THREAD_END(); }
WINBASEAPI BOOL WINAPI FreeLibrary(HMODULE) { return TRUE; }
WINBASEAPI HANDLE WINAPI CreateEventW(LPSECURITY_ATTRIBUTES, BOOL, BOOL Set, LPCWSTR)
{
    HOST_CHECK(HostEvents < _countof(HostEventSet));
    HostEventSet[HostEvents] = Set;
    HostOpenEvents++;
    return (HANDLE)(ULONG_PTR)(HOST_EVENT + HostEvents++);
}
WINBASEAPI BOOL WINAPI SetEvent(HANDLE Event) { return HostEventSet[(ULONG_PTR)Event - HOST_EVENT] = TRUE; }
WINBASEAPI DWORD WINAPI WaitForSingleObject(HANDLE Event, DWORD Time)
{
    HOST_CHECK(HostEventSet[(ULONG_PTR)Event - HOST_EVENT] || Time != INFINITE);
    return HostEventSet[(ULONG_PTR)Event - HOST_EVENT] ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}
WINBASEAPI BOOL WINAPI CloseHandle(HANDLE Handle)
{
    if ((ULONG_PTR)Handle >= HOST_EVENT && (ULONG_PTR)Handle < HOST_EVENT + HostEvents)
        HostOpenEvents--;
    else if (Handle != HOST_THREAD && Handle != (HANDLE)0x300)
        HostOpenHandles--;
    return TRUE;
}
WINBASEAPI HANDLE WINAPI GetCurrentThread(VOID) { return (HANDLE)-2; }
