/*
 * PROJECT:     LiberNT shell
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A menu of a shell link whose file or target is on a computer that may not answer
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"

/* How long a menu waits for the server of its shortcut, in milliseconds */
#define LINK_MENU_WAIT 500

struct LINK_READ
{
    volatile LONG References;
    HANDLE Done;
    CComHeapPtr<WCHAR> Path;
    CComPtr<IStream> Data;

    void Release()
    {
        LONG Left = InterlockedDecrement(&References);

        ATLASSERT(Left >= 0);
        if (Left)
            return;
        if (Done)
            CloseHandle(Done);
        delete this;
    }
};

static DWORD WINAPI LinkReadThread(LPVOID Parameter)
{
    LINK_READ *Read = (LINK_READ *)Parameter;
    CComPtr<IStream> File, Data;
    LARGE_INTEGER Start = {};
    STATSTG Stat;

    if (SUCCEEDED(SHCreateStreamOnFileW(Read->Path, STGM_READ, &File)) && SUCCEEDED(File->Stat(&Stat, STATFLAG_NONAME)))
    {
        Data.Attach(SHCreateMemStream(NULL, 0));
        if (Data && SUCCEEDED(File->CopyTo(Data, Stat.cbSize, NULL, NULL)) && SUCCEEDED(Data->Seek(Start, STREAM_SEEK_SET, NULL)))
            Read->Data = Data;
    }
    Data.Release();
    SetEvent(Read->Done);
    Read->Release();
    return 0;
}

HRESULT CShellLink::LoadInTime(PCWSTR Path)
{
    LINK_READ *Read = new LINK_READ();
    CComHeapPtr<WCHAR> Name;
    HRESULT hr = E_FAIL;

    m_LatePath.Free();
    if (!Read)
        return E_OUTOFMEMORY;
    Read->References = 1;
    Read->Done = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!Read->Done || FAILED(SHStrDupW(Path, &Read->Path)))
    {
        Read->Release();
        return E_OUTOFMEMORY;
    }
    InterlockedIncrement(&Read->References);
    if (!SHCreateThread(LinkReadThread, Read, CTF_PROCESS_REF, NULL))
    {
        Read->Release();
    }
    else if (WaitForSingleObject(Read->Done, LINK_MENU_WAIT) != WAIT_OBJECT_0)
    {
        hr = SHStrDupW(Path, &m_LatePath);
    }
    else if (Read->Data)
    {
        hr = SHStrDupW(Path, &Name);
        if (SUCCEEDED(hr))
        {
            m_FileName.Free();
            hr = Load(Read->Data);
        }
        if (SUCCEEDED(hr) && RefuseOtherLink())
            hr = E_FAIL;
        if (SUCCEEDED(hr))
        {
            m_FileName.Attach(Name.Detach());
            m_Mode = STGM_READ;
        }
    }
    Read->Release();
    return hr;
}

struct LINK_INVOKE
{
    CMINVOKECOMMANDINFOEX Info;
    CComHeapPtr<WCHAR> Path, Parameters, Directory;
};

static DWORD WINAPI LinkInvokeThread(LPVOID Parameter)
{
    LINK_INVOKE *Invoke = (LINK_INVOKE *)Parameter;
    CComPtr<IPersistFile> File;
    CComPtr<IContextMenu> Menu;

    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARG(IPersistFile, &File))) &&
        SUCCEEDED(File->Load(Invoke->Path, STGM_READ)) && SUCCEEDED(File->QueryInterface(IID_PPV_ARG(IContextMenu, &Menu))))
    {
        Menu->InvokeCommand((LPCMINVOKECOMMANDINFO)&Invoke->Info);
    }
    delete Invoke;
    return 0;
}

static HRESULT CopyInvokeText(LPCMINVOKECOMMANDINFO Info, PCSTR Text, PCWSTR TextW, CComHeapPtr<WCHAR> &Copy)
{
    if (IsUnicode(*Info) && !StrIsNullOrEmpty(TextW))
        return SHStrDupW(TextW, &Copy);
    return StrIsNullOrEmpty(Text) ? S_OK : SHStrDupA(Text, &Copy);
}

HRESULT CShellLink::InvokeLate(LPCMINVOKECOMMANDINFO Info, UINT Command, PCWSTR Path)
{
    const ULONG Kept = CMIC_MASK_FLAG_NO_UI | CMIC_MASK_HOTKEY | CMIC_MASK_PTINVOKE;
    LPCMINVOKECOMMANDINFOEX InfoEx = (LPCMINVOKECOMMANDINFOEX)Info;
    const BOOL Unicode = IsUnicode(*Info);
    LINK_INVOKE *Invoke = new LINK_INVOKE();

    if (!Invoke)
        return E_OUTOFMEMORY;
    Invoke->Info.cbSize = sizeof(Invoke->Info);
    Invoke->Info.fMask = (Info->fMask & Kept) | CMIC_MASK_NOASYNC | CMIC_MASK_UNICODE;
    Invoke->Info.hwnd = Info->hwnd;
    Invoke->Info.lpVerb = MAKEINTRESOURCEA(Command);
    Invoke->Info.lpVerbW = MAKEINTRESOURCEW(Command);
    Invoke->Info.nShow = Info->nShow;
    Invoke->Info.dwHotKey = Info->dwHotKey;
    if (Info->cbSize >= sizeof(*InfoEx))
        Invoke->Info.ptInvoke = InfoEx->ptInvoke;
    else
        Invoke->Info.fMask &= ~CMIC_MASK_PTINVOKE;
    if (FAILED(SHStrDupW(Path, &Invoke->Path)) ||
        FAILED(CopyInvokeText(Info, Info->lpParameters, Unicode ? InfoEx->lpParametersW : NULL, Invoke->Parameters)) ||
        FAILED(CopyInvokeText(Info, Info->lpDirectory, Unicode ? InfoEx->lpDirectoryW : NULL, Invoke->Directory)))
    {
        delete Invoke;
        return E_OUTOFMEMORY;
    }
    Invoke->Info.lpParametersW = Invoke->Parameters;
    Invoke->Info.lpDirectoryW = Invoke->Directory;
    if (!SHCreateThread(LinkInvokeThread, Invoke, CTF_COINIT | CTF_PROCESS_REF, NULL))
    {
        delete Invoke;
        return E_OUTOFMEMORY;
    }
    return S_OK;
}
