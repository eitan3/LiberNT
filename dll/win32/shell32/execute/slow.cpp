/*
 * PROJECT:     LiberNT shell
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Requests whose file is on another computer: a server to open, or a caller that does not wait for it
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "execute.h"
#include "../netconnect.h"

/* A name on the network that nobody can reach yet: asks for the account the server wants. FALSE goes on as with any other name */
BOOL CExecution::RunNetworkName(DWORD &Error)
{
    CComHeapPtr<ITEMIDLIST> Server;
    WCHAR Root[MAX_PATH];
    PCWSTR Rest;

    if (Has(SEE_MASK_IDLIST) || !NetSplitName(m_Name, Root, _countof(Root), &Rest) ||
        GetFileAttributesW(m_Name) != INVALID_FILE_ATTRIBUTES)
    {
        return FALSE;
    }
    if (!SHValidateUNC(m_Info->hwnd, Root, Has(SEE_MASK_FLAG_NO_UI) ? VALIDATEUNC_NOUI : 0))
    {
        Error = GetLastError();
        if (!Has(SEE_MASK_FLAG_NO_UI))
        {
            m_Reason = Error;
            Error = ERROR_CANCELLED;
        }
        return TRUE;
    }
    if (!NetIsServerName(Root) || FAILED(SHParseDisplayName(Root, NULL, &Server, 0, NULL)))
        return FALSE;
    Error = RunMenuVerb(Server);
    return Error == ERROR_SUCCESS || Error == ERROR_CANCELLED;
}

struct CSlowExecute
{
    SHELLEXECUTEINFOW Info;
    CComHeapPtr<WCHAR> Verb, File, Parameters, Directory, Class;
    CComHeapPtr<ITEMIDLIST> Pidl;
    CRegKey Key;
};

static DWORD WINAPI
SlowExecuteThread(LPVOID Parameter)
{
    CSlowExecute *Execute = (CSlowExecute *)Parameter;

    ShellExecuteExW(&Execute->Info);
    delete Execute;
    return 0;
}

static BOOL
IsSlowText(PCWSTR Text)
{
    WCHAR Path[MAX_PATH];
    DWORD Length = ExpandEnvironmentStringsW(Text, Path, _countof(Path));

    return LntIsSlowPath(Length && Length <= _countof(Path) ? Path : Text);
}

/* IPersistFile would look for the target in the working directory, which another computer can keep */
static BOOL
IsSlowLink(PCWSTR File)
{
    CComPtr<IShellLinkW> Link;
    CComPtr<IPersistStream> Persist;
    CComPtr<IStream> Stream;
    WCHAR Path[MAX_PATH];

    if (FAILED(SHCreateStreamOnFileEx(File, STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, NULL, &Stream)) ||
        FAILED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARG(IShellLinkW, &Link))) ||
        FAILED(Link->QueryInterface(IID_PPV_ARG(IPersistStream, &Persist))) || FAILED(Persist->Load(Stream)))
        return FALSE;
    return (Link->GetPath(Path, _countof(Path), NULL, SLGP_RAWPATH) == S_OK && IsSlowText(Path)) ||
           (Link->GetWorkingDirectory(Path, _countof(Path)) == S_OK && IsSlowText(Path));
}

static BOOL
IsSlowToExecute(const SHELLEXECUTEINFOW *sei)
{
    WCHAR Path[MAX_PATH];

    if ((sei->lpFile && LntIsSlowPath(sei->lpFile)) || (sei->lpDirectory && LntIsSlowPath(sei->lpDirectory)))
        return TRUE;
    if (sei->lpFile && !_wcsicmp(PathFindExtensionW(sei->lpFile), L".lnk") && IsSlowLink(sei->lpFile))
        return TRUE;
    if (!(sei->fMask & SEE_MASK_IDLIST) || !sei->lpIDList || !SHGetPathFromIDListW((PCIDLIST_ABSOLUTE)sei->lpIDList, Path))
        return FALSE;
    return LntIsSlowPath(Path) || (!_wcsicmp(PathFindExtensionW(Path), L".lnk") && IsSlowLink(Path));
}

BOOL
ExecuteSlowRequest(LPSHELLEXECUTEINFOW sei)
{
    const ULONG Waiting = SEE_MASK_NOASYNC | SEE_MASK_NOCLOSEPROCESS | SEE_MASK_WAITFORINPUTIDLE | SEE_MASK_FLAG_HINST_IS_SITE |
                          (SEE_MASK_INVOKEIDLIST & ~SEE_MASK_IDLIST);
    const ULONG Title = SEE_MASK_HASLINKNAME | SEE_MASK_HASTITLE;
    CSlowExecute *Execute;
    BOOL Copied;

    if (!(sei->fMask & SEE_MASK_ASYNCOK) || (sei->fMask & Waiting) || !IsSlowToExecute(sei))
        return FALSE;
    Execute = new CSlowExecute();
    if (!Execute)
        return FALSE;
    Execute->Info = *sei;
    Execute->Info.fMask = (sei->fMask & ~SEE_MASK_ASYNCOK) | SEE_MASK_NOASYNC;
    Copied = (!sei->lpVerb || SUCCEEDED(SHStrDupW(sei->lpVerb, &Execute->Verb))) &&
             (!sei->lpFile || SUCCEEDED(SHStrDupW(sei->lpFile, &Execute->File))) &&
             (!sei->lpParameters || SUCCEEDED(SHStrDupW(sei->lpParameters, &Execute->Parameters))) &&
             (!sei->lpDirectory || SUCCEEDED(SHStrDupW(sei->lpDirectory, &Execute->Directory)));
    Execute->Info.lpClass = NULL;
    if (Copied && sei->lpClass && ((sei->fMask & Title) || (sei->fMask & SEE_MASK_CLASSKEY) == SEE_MASK_CLASSNAME))
    {
        Copied = SUCCEEDED(SHStrDupW(sei->lpClass, &Execute->Class));
        Execute->Info.lpClass = Execute->Class;
    }
    if (Copied && (sei->fMask & SEE_MASK_IDLIST) && sei->lpIDList)
    {
        Execute->Pidl.Attach(ILClone((LPCITEMIDLIST)sei->lpIDList));
        Copied = Execute->Pidl != NULL;
    }
    if (Copied && (sei->fMask & SEE_MASK_CLASSKEY) == SEE_MASK_CLASSKEY && sei->hkeyClass)
        Copied = Execute->Key.Open(sei->hkeyClass, L"", KEY_READ) == ERROR_SUCCESS;
    Execute->Info.lpVerb = Execute->Verb;
    Execute->Info.lpFile = Execute->File;
    Execute->Info.lpParameters = Execute->Parameters;
    Execute->Info.lpDirectory = Execute->Directory;
    Execute->Info.lpIDList = (LPITEMIDLIST)Execute->Pidl;
    Execute->Info.hkeyClass = Execute->Key;
    if (!Copied || !SHCreateThread(SlowExecuteThread, Execute, CTF_COINIT | CTF_PROCESS_REF, NULL))
    {
        delete Execute;
        return FALSE;
    }
    sei->hProcess = NULL;
    sei->hInstApp = (HINSTANCE)UlongToHandle(42);
    return TRUE;
}
