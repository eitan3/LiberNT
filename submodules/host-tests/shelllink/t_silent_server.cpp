/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A link whose target or file is on a server that answers at once, late, or only after the link is gone
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include "shelllinkworld.h"

static const WCHAR Target[] = L"N:\\tools\\a.exe", Shared[] = L"\\\\server\\share\\a.lnk";
static WCHAR Text[MAX_PATH];

HRESULT WINAPI CoCreateInstance(REFCLSID Class, LPUNKNOWN, DWORD, REFIID Interface, LPVOID *Object)
{
    HOST_CHECK(IsEqualCLSID(Class, CLSID_ShellLink));
    return ShellObjectCreator<CShellLink>(Interface, Object);
}

static void CheckNothingLeft(const char *Name)
{
    HOST_CHECK_MSG(!HostLateThreads && !HostOpenEvents, "%s: %u threads and %u events left", Name, HostLateThreads, HostOpenEvents);
}

static void TestResolve()
{
    HOST_LINK Link;

    HOST_CHECK(Link.Link->SetPath(Target) == S_OK);
    HOST_CHECK(Link.Link->Resolve(NULL, SLR_NO_UI) == S_OK);
    CheckNothingLeft("server answers");

    HostServerSilent = TRUE;
    HOST_CHECK(Link.Link->Resolve(NULL, SLR_NO_UI) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    HOST_CHECK(Link.Link->Resolve(NULL, SLR_NO_UI | (50 << 16)) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    HOST_CHECK(HostLateThreads == 2);
    HOST_CHECK(Link.Link->GetPath(Text, _countof(Text), NULL, 0) == S_OK && !wcscmp(Text, Target));
    HostServerAnswers();
    CheckNothingLeft("server answers late");

    /* The link is gone before its server answers */
    HostServerSilent = TRUE;
    {
        HOST_LINK Short;

        HOST_CHECK(Short.Link->SetPath(Target) == S_OK);
        HOST_CHECK(Short.Link->Resolve(NULL, SLR_NO_UI) == HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    HostServerAnswers();
    CheckNothingLeft("link gone first");

    /* A target of this computer needs no thread */
    HostServerSilent = TRUE;
    HOST_CHECK(Link.Link->SetPath(L"C:\\data\\a.txt") == S_OK);
    HOST_CHECK(Link.Link->Resolve(NULL, SLR_NO_UI) == S_OK && !HostLateThreads);
    HostServerSilent = FALSE;
}

static HRESULT Invoke(CShellLink *Link, DWORD Mask, PCSTR Verb = "open")
{
    CMINVOKECOMMANDINFO Info = { sizeof(Info), Mask, (HWND)3, Verb, NULL, NULL, SW_SHOWNORMAL };

    HostExecutes = 0;
    return Link->InvokeCommand(&Info);
}

static void TestMenu()
{
    HOST_LINK Saved;

    HOST_CHECK(Saved.Link->SetPath(Target) == S_OK);
    HOST_CHECK(Saved.File->Save(Shared, TRUE) == S_OK);
    for (UINT i = 0; i < 2; i++)
    {
        CComObject<CShellLink> *Link;

        HOST_CHECK(SUCCEEDED(CComObject<CShellLink>::CreateInstance(&Link)));
        Link->AddRef();
        HostServerSilent = i;
        HOST_CHECK(Link->LoadInTime(Shared) == S_OK);
        HOST_CHECK(HostLateThreads == i && !!Link->m_LatePath == !!i);

        /* The window goes on, and the command follows when the server answers */
        HOST_CHECK(Invoke(Link, i ? 0 : CMIC_MASK_ASYNCOK) == S_OK);
        HOST_CHECK(HostLateThreads == 2 * i && HostExecutes == !i);
        Link->Release();
        HostServerAnswers();
        HOST_CHECK_MSG(HostExecutes == 1 && !wcscmp(HostFile, Target), "way %u: %u starts", i, HostExecutes);
        CheckNothingLeft(i ? "menu of a silent server" : "menu of a server");
    }
}

int main()
{
    HostAdd(L"N:\\tools\\a.exe");
    HostAdd(L"C:\\data\\a.txt");
    TestResolve();
    TestMenu();
    return HOST_CHECK_DONE();
}
