/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The network status windows never run on the thread of the taskbar
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include <apitest.h>
#include <winreg.h>
#include <winuser.h>
#include <psapi.h>

#define DELAY_LOAD_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\ShellServiceObjectDelayLoad"
#define CONNECTION_TRAY L"{7007ACCF-3202-11D1-AAD2-00805FC1270E}"

typedef struct
{
    HANDLE Process;
    DWORD ProcessId;
    DWORD TaskbarThread;
    ULONG Count;
} TRAY_SEARCH;

static BOOL CALLBACK CheckWindow(HWND Window, LPARAM lParam)
{
    TRAY_SEARCH *Search = (TRAY_SEARCH *)lParam;
    WCHAR Module[MAX_PATH];
    DWORD Process, Thread, Length;

    Thread = GetWindowThreadProcessId(Window, &Process);
    if (Process != Search->ProcessId)
        return TRUE;
    Length = GetModuleBaseNameW(Search->Process, (HMODULE)GetWindowLongPtrW(Window, GWLP_HINSTANCE),
                                Module, ARRAYSIZE(Module));
    if (!Length || lstrcmpiW(Module, L"netshell.dll"))
        return TRUE;
    Search->Count++;
    ok(Thread != Search->TaskbarThread, "window %p of netshell.dll runs on the taskbar's thread\n", Window);
    return TRUE;
}

static void TestRegistration(void)
{
    WCHAR Name[MAX_PATH], Data[64];
    DWORD Index, NameLength, Size, Type;
    LSTATUS Status;
    HKEY Key;

    Status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, DELAY_LOAD_KEY, 0, KEY_QUERY_VALUE, &Key);
    ok(Status == ERROR_SUCCESS, "RegOpenKeyExW returned %ld\n", Status);
    if (Status != ERROR_SUCCESS)
        return;
    for (Index = 0;; Index++)
    {
        NameLength = ARRAYSIZE(Name);
        Size = sizeof(Data) - sizeof(WCHAR);
        ZeroMemory(Data, sizeof(Data));
        Status = RegEnumValueW(Key, Index, Name, &NameLength, NULL, &Type, (LPBYTE)Data, &Size);
        if (Status == ERROR_NO_MORE_ITEMS)
            break;
        ok(Status == ERROR_SUCCESS, "value %lu: %ld\n", Index, Status);
        if (Status != ERROR_SUCCESS)
            break;
        ok(Type != REG_SZ || lstrcmpiW(Data, CONNECTION_TRAY),
           "'%ls' starts the network status on the taskbar's thread\n", Name);
    }
    RegCloseKey(Key);
}

START_TEST(TrayStatusThread)
{
    TRAY_SEARCH Search = { 0 };
    HWND Taskbar;

    TestRegistration();

    Taskbar = FindWindowW(L"Shell_TrayWnd", NULL);
    if (!Taskbar)
    {
        skip("no taskbar\n");
        return;
    }
    Search.TaskbarThread = GetWindowThreadProcessId(Taskbar, &Search.ProcessId);
    Search.Process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, Search.ProcessId);
    ok(Search.Process != NULL, "OpenProcess failed: %lu\n", GetLastError());
    if (!Search.Process)
        return;
    EnumWindows(CheckWindow, (LPARAM)&Search);
    trace("%lu windows of netshell.dll in the process of the taskbar\n", Search.Count);
    CloseHandle(Search.Process);
}
