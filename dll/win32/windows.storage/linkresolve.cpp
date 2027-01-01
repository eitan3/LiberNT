/*
 * PROJECT:     LiberNT shell
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Find the target of a shell link
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"
#include <appmgmt.h>
#include <errhandlingapi.h>
#include <libernt/netfolder.h>

/* S_FALSE for a missing target, E_ACCESSDENIED for a closed one. The buffer has room for MAX_PATH characters */
static HRESULT CheckTarget(PWSTR Path)
{
    static const WCHAR Extensions[][5] = { L".pif", L".com", L".exe", L".bat", L".lnk", L".cmd" };
    DWORD Attributes, Error, OldMode;
    size_t Length;

    if ((PathGetDriveNumberW(Path) < 0 && !PathIsUNCW(Path)) || PathIsUNCServerW(Path) || PathIsUNCServerShareW(Path))
        return S_OK;

    SetThreadErrorMode(GetThreadErrorMode() | SEM_FAILCRITICALERRORS, &OldMode);
    Attributes = GetFileAttributesW(Path);
    Error = GetLastError();

    Length = wcslen(Path);
    if (Attributes == INVALID_FILE_ATTRIBUTES && Error == ERROR_FILE_NOT_FOUND &&
        !*PathFindExtensionW(Path) && Length + _countof(Extensions[0]) <= MAX_PATH)
    {
        for (UINT i = 0; i < _countof(Extensions) && Attributes == INVALID_FILE_ATTRIBUTES; i++)
        {
            StringCchCopyW(Path + Length, _countof(Extensions[0]), Extensions[i]);
            Attributes = GetFileAttributesW(Path);
        }
        if (Attributes == INVALID_FILE_ATTRIBUTES)
            Path[Length] = UNICODE_NULL;
    }
    SetThreadErrorMode(OldMode, NULL);
    if (Attributes != INVALID_FILE_ATTRIBUTES)
        return S_OK;

    switch (Error)
    {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
        case ERROR_INVALID_NAME:
        case ERROR_BAD_PATHNAME:
        case ERROR_BAD_NETPATH:
        case ERROR_BAD_NET_NAME:
        case ERROR_NETWORK_UNREACHABLE:
        case ERROR_HOST_UNREACHABLE:
            return S_FALSE;

        case ERROR_ACCESS_DENIED:
            return PathIsUNCW(Path) ? S_OK : E_ACCESSDENIED;

        default:
            return S_OK;
    }
}

static void ShowMissingTarget(HWND Window, PCWSTR Path)
{
    CStringW Text;
    WCHAR Message[512];

    if (!FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, ERROR_FILE_NOT_FOUND,
                        LANG_USER_DEFAULT, Message, _countof(Message), NULL))
    {
        Message[0] = UNICODE_NULL;
    }
    Text.Format(L"%s\n\n%s", Path, Message);
    MessageBoxW(Window, Text, NULL, MB_OK | MB_ICONERROR);
}

/* Asks the installer for the file, which may install it first */
HRESULT CShellLink::ResolveInstallerTarget()
{
    WCHAR Descriptor[MAX_PATH], Path[MAX_PATH];
    DWORD Count = _countof(Path);
    LONG Error;

    if (!GetPathBlock(EXP_DARWIN_ID_SIG, SLDF_HAS_DARWINID, FALSE, Descriptor))
        return E_FAIL;
    Error = CommandLineFromMsiDescriptor(Descriptor, Path, &Count);
    /* TODO: a failure is not shown to the user */
    if (Error != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(Error);
    PathUnquoteSpacesW(Path);
    return SetTargetPath(Path);
}

/* A target that turns out to be another link is none */
HRESULT CShellLink::SetFoundTarget(PCWSTR Path)
{
    const HRESULT hr = SetTargetPath(Path);

    if (SUCCEEDED(hr))
        RefuseOtherLink();
    return hr;
}

/* How long a caller without a window waits for the target when it names no time of its own, in milliseconds */
#define LINK_RESOLVE_WAIT 3000

struct TARGET_CHECK
{
    volatile LONG References;
    HANDLE Done;
    HANDLE Token;
    HMODULE Module;
    CComHeapPtr<WCHAR> Stored, Beside;
    WCHAR Path[MAX_PATH];
    BOOL Moved;
    HRESULT Result;

    void Run()
    {
        WCHAR Other[MAX_PATH];

        Result = CheckTarget(Path);
        /* TODO: neither the tracking service nor a search looks for a moved target */
        if (Result != S_FALSE)
            return;
        Moved = Stored && SUCCEEDED(StringCchCopyW(Other, _countof(Other), Stored)) && !PathIsRelativeW(Other) &&
                CheckTarget(Other) == S_OK;
        if (!Moved)
            Moved = Beside && SUCCEEDED(StringCchCopyW(Other, _countof(Other), Beside)) && !PathIsRelativeW(Other) &&
                    CheckTarget(Other) == S_OK;
        if (Moved)
            StringCchCopyW(Path, _countof(Path), Other);
    }

    void Release()
    {
        LONG Left = InterlockedDecrement(&References);

        ATLASSERT(Left >= 0);
        if (Left)
            return;
        if (Done)
            CloseHandle(Done);
        if (Token)
            CloseHandle(Token);
        delete this;
    }
};

static DWORD WINAPI TargetCheckThread(LPVOID Parameter)
{
    TARGET_CHECK *Check = (TARGET_CHECK *)Parameter;
    HMODULE Module = Check->Module;

    if (!Check->Token || SetThreadToken(NULL, Check->Token))
        Check->Run();
    SetEvent(Check->Done);
    Check->Release();
    FreeLibraryAndExitThread(Module, 0);
}

/* FALSE when the time ran out: the check then belongs to its thread */
static BOOL RunInTime(TARGET_CHECK *Check, DWORD Limit)
{
    HANDLE Thread;

    if (Limit == INFINITE ||
        (!LntIsSlowPath(Check->Path) && !(Check->Stored && LntIsSlowPath(Check->Stored)) &&
         !(Check->Beside && LntIsSlowPath(Check->Beside))))
    {
        Check->Run();
        return TRUE;
    }
    if (!OpenThreadToken(GetCurrentThread(), TOKEN_IMPERSONATE, TRUE, &Check->Token))
    {
        Check->Token = NULL;
        if (GetLastError() != ERROR_NO_TOKEN)
            return TRUE;
    }
    Check->Done = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!Check->Done ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)TargetCheckThread, &Check->Module))
    {
        Check->Result = E_OUTOFMEMORY;
        return TRUE;
    }
    InterlockedIncrement(&Check->References);
    Thread = CreateThread(NULL, 0, TargetCheckThread, Check, 0, NULL);
    if (!Thread)
    {
        FreeLibrary(Check->Module);
        Check->Release();
        Check->Result = E_OUTOFMEMORY;
        return TRUE;
    }
    CloseHandle(Thread);
    return WaitForSingleObject(Check->Done, Limit) == WAIT_OBJECT_0;
}

/* The buffer has room for MAX_PATH characters and gets the path that was found, or the one that is missing */
HRESULT CShellLink::ResolveTarget(PWSTR Path, DWORD Limit)
{
    WCHAR Current[MAX_PATH], Beside[MAX_PATH];
    TARGET_CHECK *Check;
    BOOL Moved = FALSE;
    HRESULT hr;

    if (!GetTargetPath(Path))
        return S_OK;

    Check = new TARGET_CHECK();
    if (!Check)
        return E_OUTOFMEMORY;
    Check->References = 1;
    Check->Result = E_ACCESSDENIED;
    hr = StringCchCopyW(Check->Path, _countof(Check->Path), Path);
    if (SUCCEEDED(hr) && m_Location.Path)
        hr = SHStrDupW(m_Location.Path, &Check->Stored);
    if (SUCCEEDED(hr) && GetRelativeTarget(Beside))
        hr = SHStrDupW(Beside, &Check->Beside);
    if (SUCCEEDED(hr) && !RunInTime(Check, Limit))
    {
        hr = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    else if (SUCCEEDED(hr))
    {
        hr = Check->Result;
        Moved = Check->Moved;
        ATLASSERT(!Moved || hr == S_FALSE);
        StringCchCopyW(Path, MAX_PATH, Check->Path);
    }
    Check->Release();

    if (Moved)
    {
        SetPathBlock(EXP_SZ_LINK_SIG, SLDF_HAS_EXP_SZ, NULL);
        return SetFoundTarget(Path);
    }

    if (hr == S_OK && !PathIsRelativeW(Path) &&
        (!m_Target || ((m_Header.dwFlags & SLDF_HAS_EXP_SZ) &&
                       (!SHGetPathFromIDListW(m_Target, Current) || lstrcmpiW(Current, Path)))))
    {
        return SetFoundTarget(Path);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE CShellLink::Resolve(HWND Window, DWORD Flags)
{
    DWORD Limit = HIWORD(Flags);

    if (!(Flags & SLR_NO_UI))
        Limit = INFINITE;
    else if (!Limit || Limit == 0xFFFF)
        Limit = LINK_RESOLVE_WAIT;
    return ResolveInTime(Window, Flags, Limit);
}

HRESULT CShellLink::ResolveInTime(HWND Window, DWORD Flags, DWORD Limit)
{
    WCHAR Path[MAX_PATH];
    HRESULT hr;

    if (m_Header.dwFlags & SLDF_HAS_DARWINID)
        return ResolveInstallerTarget();

    hr = ResolveTarget(Path, Limit);
    if (hr == S_FALSE && !(Flags & SLR_NO_UI))
        ShowMissingTarget(Window, Path);
    if (hr == S_OK && m_Dirty && (Flags & SLR_UPDATE) && m_FileName)
        Save((LPCOLESTR)NULL, TRUE);
    return hr;
}

HRESULT STDMETHODCALLTYPE CShellLink::Resolve(HWND Window, ULONG Flags, ULONG Restrictions)
{
    return Resolve(Window, (DWORD)Flags);
}

HRESULT STDMETHODCALLTYPE
CShellLink::GetIDs(DOMAIN_RELATIVE_OBJECTID *Current, DOMAIN_RELATIVE_OBJECTID *Birth, MACHINE_ID *Machine)
{
    const EXP_TRACKER *Tracker = (const EXP_TRACKER *)SHFindDataBlock(m_Blocks, EXP_TRACKER_SIG);

    if (!Tracker || Tracker->dbh.cbSize < sizeof(*Tracker) || Tracker->nLength < sizeof(*Tracker) - sizeof(Tracker->dbh))
        return E_UNEXPECTED;
    if (Current)
    {
        Current->guidVolume = Tracker->guidDroidVolume;
        Current->guidObject = Tracker->guidDroidObject;
    }
    if (Birth)
    {
        Birth->guidVolume = Tracker->guidDroidBirthVolume;
        Birth->guidObject = Tracker->guidDroidBirthObject;
    }
    if (Machine)
        CopyMemory(Machine->szMachine, Tracker->szMachineID, sizeof(Machine->szMachine));
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CShellLink::CancelSearch()
{
    return S_OK;
}
