/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the older hosting functions after ICLRRuntimeInfo::BindAsLegacyV2Runtime
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#define COBJMACROS
#include <windef.h>
#include <winbase.h>
#include <objbase.h>
#include <initguid.h>
#include <corerror.h>
#include <mscoree.h>
#include <metahost.h>

typedef HRESULT (WINAPI *PFN_CLRCreateInstance)(REFCLSID, REFIID, void **);
typedef HRESULT (WINAPI *PFN_GetCORVersion)(LPWSTR, DWORD, DWORD *);
typedef HRESULT (WINAPI *PFN_CorBindToRuntimeEx)(LPCWSTR, LPCWSTR, DWORD, REFCLSID, REFIID, void **);
typedef HRESULT (WINAPI *PFN_CorBindToRuntimeHost)(LPCWSTR, LPCWSTR, LPCWSTR, void *, DWORD, REFCLSID, REFIID, void **);
typedef HRESULT (WINAPI *PFN_CorBindToCurrentRuntime)(LPCWSTR, REFCLSID, REFIID, void **);
typedef HRESULT (WINAPI *PFN_LoadLibraryShim)(LPCWSTR, LPCWSTR, void *, HMODULE *);

static const WCHAR v4[] = L"v4.0.30319";
static const WCHAR *const Versions[] = { NULL, L"v1.1.4322", L"v2.0.50727", L"v4.0.30319" };

static void TestBinding(ICLRMetaHost *MetaHost, ICLRRuntimeInfo *Info)
{
    ICLRRuntimeInfo *Bound;
    HRESULT hr;

    Bound = (ICLRRuntimeInfo *)0xdeadbeef;
    hr = ICLRMetaHost_QueryLegacyV2RuntimeBinding(MetaHost, &IID_ICLRRuntimeInfo, (void **)&Bound);
    ok_hex(hr, S_FALSE);
    ok(Bound == NULL, "got %p before the binding\n", Bound);

    hr = ICLRRuntimeInfo_BindAsLegacyV2Runtime(Info);
    ok_hex(hr, S_OK);
    hr = ICLRRuntimeInfo_BindAsLegacyV2Runtime(Info);
    ok_hex(hr, S_OK);

    Bound = NULL;
    hr = ICLRMetaHost_QueryLegacyV2RuntimeBinding(MetaHost, &IID_ICLRRuntimeInfo, (void **)&Bound);
    ok_hex(hr, S_OK);
    ok(Bound == Info, "got %p, not %p\n", Bound, Info);
    if (SUCCEEDED(hr) && Bound)
        ICLRRuntimeInfo_Release(Bound);

    Bound = (ICLRRuntimeInfo *)0xdeadbeef;
    hr = ICLRMetaHost_QueryLegacyV2RuntimeBinding(MetaHost, &IID_ICLRMetaHost, (void **)&Bound);
    ok_hex(hr, E_NOINTERFACE);
    ok(Bound == NULL, "got %p for a wrong interface\n", Bound);
}

static void TestVersion(HMODULE Mscoree, ICLRRuntimeInfo *Info)
{
    PFN_GetCORVersion pGetCORVersion = (PFN_GetCORVersion)GetProcAddress(Mscoree, "GetCORVersion");
    PFN_GetCORVersion pGetCORSystemDirectory = (PFN_GetCORVersion)GetProcAddress(Mscoree, "GetCORSystemDirectory");
    WCHAR Buffer[MAX_PATH], Directory[MAX_PATH];
    DWORD Length;
    HRESULT hr;

    hr = ICLRRuntimeInfo_BindAsLegacyV2Runtime(Info);
    ok_hex(hr, S_OK);

    Buffer[0] = UNICODE_NULL;
    hr = pGetCORVersion(Buffer, RTL_NUMBER_OF(Buffer), &Length);
    ok_hex(hr, S_OK);
    ok(!lstrcmpW(Buffer, v4), "got the version %S\n", Buffer);

    Length = RTL_NUMBER_OF(Directory);
    hr = ICLRRuntimeInfo_GetRuntimeDirectory(Info, Directory, &Length);
    ok_hex(hr, S_OK);
    Buffer[0] = UNICODE_NULL;
    hr = pGetCORSystemDirectory(Buffer, RTL_NUMBER_OF(Buffer), &Length);
    ok_hex(hr, S_OK);
    ok(!lstrcmpiW(Buffer, Directory), "got the folder %S, not %S\n", Buffer, Directory);
}

static void TestLoadLibraryShim(HMODULE Mscoree, ICLRRuntimeInfo *Info)
{
    PFN_LoadLibraryShim pLoadLibraryShim = (PFN_LoadLibraryShim)GetProcAddress(Mscoree, "LoadLibraryShim");
    HMODULE Module = NULL, Expected = NULL;
    HRESULT hr;

    hr = ICLRRuntimeInfo_BindAsLegacyV2Runtime(Info);
    ok_hex(hr, S_OK);
    hr = pLoadLibraryShim(L"fusion.dll", v4, NULL, &Expected);
    ok_hex(hr, S_OK);
    hr = pLoadLibraryShim(L"fusion.dll", NULL, NULL, &Module);
    ok_hex(hr, S_OK);
    ok(Module == Expected, "got the module %p, not %p\n", Module, Expected);
}

static void TestCorBind(HMODULE Mscoree, ICLRRuntimeInfo *Info, int Function, LPCWSTR Version)
{
    PFN_CorBindToRuntimeEx pCorBindToRuntimeEx = (PFN_CorBindToRuntimeEx)GetProcAddress(Mscoree, "CorBindToRuntimeEx");
    PFN_CorBindToRuntimeHost pCorBindToRuntimeHost = (PFN_CorBindToRuntimeHost)GetProcAddress(Mscoree, "CorBindToRuntimeHost");
    PFN_CorBindToCurrentRuntime pCorBindToCurrentRuntime = (PFN_CorBindToCurrentRuntime)GetProcAddress(Mscoree, "CorBindToCurrentRuntime");
    ICLRRuntimeHost *Host = NULL;
    DWORD Flags = 0xdeadbeef;
    HRESULT hr;

    hr = ICLRRuntimeInfo_BindAsLegacyV2Runtime(Info);
    ok_hex(hr, S_OK);

    if (Function == 0)
        hr = pCorBindToRuntimeEx(Version, NULL, STARTUP_SERVER_GC, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
    else if (Function == 1)
        hr = pCorBindToRuntimeHost(Version, NULL, NULL, NULL, STARTUP_SERVER_GC, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
    else
        hr = pCorBindToCurrentRuntime(NULL, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
    ok(hr == S_FALSE, "function %d, version %S: got %08lx\n", Function, Version ? Version : L"-", hr);
    ok(Host != NULL, "function %d, version %S: got no host\n", Function, Version ? Version : L"-");

    hr = ICLRRuntimeInfo_GetDefaultStartupFlags(Info, &Flags, NULL, NULL);
    ok_hex(hr, S_OK);
    ok(Flags == STARTUP_CONCURRENT_GC, "function %d, version %S: got the startup flags %08lx\n", Function, Version ? Version : L"-", Flags);
}

static void TestCorBindBinds(HMODULE Mscoree, ICLRMetaHost *MetaHost, ICLRRuntimeInfo *Info, int Function, DWORD StartupFlags)
{
    PFN_CorBindToRuntimeEx pCorBindToRuntimeEx = (PFN_CorBindToRuntimeEx)GetProcAddress(Mscoree, "CorBindToRuntimeEx");
    PFN_CorBindToRuntimeHost pCorBindToRuntimeHost = (PFN_CorBindToRuntimeHost)GetProcAddress(Mscoree, "CorBindToRuntimeHost");
    PFN_GetCORVersion pGetCORVersion = (PFN_GetCORVersion)GetProcAddress(Mscoree, "GetCORVersion");
    ICLRRuntimeInfo *Bound = NULL;
    ICLRRuntimeHost *Host = NULL;
    WCHAR Buffer[MAX_PATH] = L"";
    DWORD Flags = 0xdeadbeef, Length;
    HRESULT hr;
    int i;

    if (Function == 0)
        hr = pCorBindToRuntimeEx(v4, NULL, StartupFlags, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
    else
        hr = pCorBindToRuntimeHost(v4, NULL, NULL, NULL, StartupFlags, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
    ok_hex(hr, S_OK);
    ok(Host != NULL, "function %d: got no host\n", Function);

    hr = ICLRMetaHost_QueryLegacyV2RuntimeBinding(MetaHost, &IID_ICLRRuntimeInfo, (void **)&Bound);
    ok_hex(hr, S_OK);
    if (SUCCEEDED(hr) && Bound)
    {
        Length = RTL_NUMBER_OF(Buffer);
        hr = ICLRRuntimeInfo_GetVersionString(Bound, Buffer, &Length);
        ok_hex(hr, S_OK);
        ICLRRuntimeInfo_Release(Bound);
    }
    ok(!lstrcmpW(Buffer, v4), "function %d: got the version %S\n", Function, Buffer);
    Buffer[0] = UNICODE_NULL;

    for (i = 0; i < RTL_NUMBER_OF(Versions); i++)
    {
        Host = NULL;
        hr = pCorBindToRuntimeEx(Versions[i], NULL, STARTUP_CONCURRENT_GC, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
        ok(hr == S_FALSE, "function %d, version %S: got %08lx\n", Function, Versions[i] ? Versions[i] : L"-", hr);
        ok(Host != NULL, "function %d, version %S: got no host\n", Function, Versions[i] ? Versions[i] : L"-");
    }

    hr = ICLRRuntimeInfo_GetDefaultStartupFlags(Info, &Flags, NULL, NULL);
    ok_hex(hr, S_OK);
    ok(Flags == StartupFlags, "function %d: got the startup flags %08lx, not %08lx\n", Function, Flags, StartupFlags);

    hr = pGetCORVersion(Buffer, RTL_NUMBER_OF(Buffer), &Length);
    ok_hex(hr, S_OK);
    ok(!lstrcmpW(Buffer, v4), "got the version %S\n", Buffer);

    hr = ICLRRuntimeInfo_BindAsLegacyV2Runtime(Info);
    ok_hex(hr, S_OK);
}

static void TestNotBinding(HMODULE Mscoree, ICLRMetaHost *MetaHost, ICLRRuntimeInfo *Info)
{
    PFN_LoadLibraryShim pLoadLibraryShim = (PFN_LoadLibraryShim)GetProcAddress(Mscoree, "LoadLibraryShim");
    ICLRRuntimeInfo *Bound = (ICLRRuntimeInfo *)0xdeadbeef;
    ICLRRuntimeHost *Host = NULL;
    HMODULE Module;
    HRESULT hr;

    hr = pLoadLibraryShim(L"fusion.dll", v4, NULL, &Module);
    ok_hex(hr, S_OK);
    hr = ICLRRuntimeInfo_GetInterface(Info, &CLSID_CLRRuntimeHost, &IID_ICLRRuntimeHost, (void **)&Host);
    ok_hex(hr, S_OK);

    hr = ICLRMetaHost_QueryLegacyV2RuntimeBinding(MetaHost, &IID_ICLRRuntimeInfo, (void **)&Bound);
    ok_hex(hr, S_FALSE);
    ok(Bound == NULL, "got %p without a binding\n", Bound);
}

static void RunCase(int Case)
{
    PFN_CLRCreateInstance pCLRCreateInstance;
    ICLRRuntimeInfo *Info = NULL;
    ICLRMetaHost *MetaHost = NULL;
    HMODULE Mscoree;
    HRESULT hr;

    Mscoree = LoadLibraryW(L"mscoree.dll");
    pCLRCreateInstance = (PFN_CLRCreateInstance)GetProcAddress(Mscoree, "CLRCreateInstance");
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = pCLRCreateInstance(&CLSID_CLRMetaHost, &IID_ICLRMetaHost, (void **)&MetaHost);
    ok_hex(hr, S_OK);
    hr = ICLRMetaHost_GetRuntime(MetaHost, v4, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, S_OK);

    if (Case == 0)
        TestBinding(MetaHost, Info);
    else if (Case == 1)
        TestVersion(Mscoree, Info);
    else if (Case == 2)
        TestLoadLibraryShim(Mscoree, Info);
    else if (Case < 7)
        TestCorBind(Mscoree, Info, 0, Versions[Case - 3]);
    else if (Case < 11)
        TestCorBind(Mscoree, Info, 1, Versions[Case - 7]);
    else if (Case == 11)
        TestCorBind(Mscoree, Info, 2, NULL);
    else if (Case < 14)
        TestCorBindBinds(Mscoree, MetaHost, Info, Case - 12, 0);
    else if (Case < 16)
        TestCorBindBinds(Mscoree, MetaHost, Info, Case - 14, STARTUP_SERVER_GC);
    else
        TestNotBinding(Mscoree, MetaHost, Info);
}

START_TEST(LegacyBinding)
{
    PFN_CLRCreateInstance pCLRCreateInstance;
    ICLRRuntimeInfo *Info = NULL;
    ICLRMetaHost *MetaHost = NULL;
    HMODULE Mscoree;
    HRESULT hr;
    char **argv;
    int argc, Case;

    argc = winetest_get_mainargs(&argv);
    if (argc > 2)
    {
        RunCase(atoi(argv[2]));
        return;
    }

    Mscoree = LoadLibraryW(L"mscoree.dll");
    pCLRCreateInstance = Mscoree ? (PFN_CLRCreateInstance)GetProcAddress(Mscoree, "CLRCreateInstance") : NULL;
    hr = pCLRCreateInstance ? pCLRCreateInstance(&CLSID_CLRMetaHost, &IID_ICLRMetaHost, (void **)&MetaHost) : E_FAIL;
    if (SUCCEEDED(hr))
    {
        hr = ICLRMetaHost_GetRuntime(MetaHost, v4, &IID_ICLRRuntimeInfo, (void **)&Info);
        ICLRMetaHost_Release(MetaHost);
    }
    if (FAILED(hr))
    {
        skip("No runtime of version 4 is installed\n");
        return;
    }
    ICLRRuntimeInfo_Release(Info);

    /* The binding stays until the process ends, so each case needs a process of its own. */
    for (Case = 0; Case < 17; Case++)
    {
        STARTUPINFOA StartupInfo = { sizeof(StartupInfo) };
        PROCESS_INFORMATION ProcessInfo;
        char CommandLine[MAX_PATH + 32];
        BOOL Created;

        sprintf(CommandLine, "\"%s\" LegacyBinding %d", argv[0], Case);
        Created = CreateProcessA(NULL, CommandLine, NULL, NULL, TRUE, 0, NULL, NULL, &StartupInfo, &ProcessInfo);
        ok(Created, "case %d: CreateProcess failed with %lu\n", Case, GetLastError());
        if (!Created)
            continue;
        winetest_wait_child_process(ProcessInfo.hProcess);
        CloseHandle(ProcessInfo.hThread);
        CloseHandle(ProcessInfo.hProcess);
    }
}
