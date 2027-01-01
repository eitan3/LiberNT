/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the runtime that ICLRMetaHostPolicy::GetRequestedRuntime chooses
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

static const WCHAR v4[] = L"v4.0.30319";

static const char RequiredConfig[] =
    "<?xml version=\"1.0\"?><configuration><startup>"
    "<requiredRuntime version=\"v4.0.30319\"/></startup></configuration>";
static const char SupportedConfig[] =
    "<?xml version=\"1.0\"?><configuration><startup>"
    "<supportedRuntime version=\"v4.0.30319\"/></startup></configuration>";
static const char EmptyConfig[] =
    "<?xml version=\"1.0\"?><configuration><startup/></configuration>";

static IStream *CreateConfig(const char *Text)
{
    IStream *Stream = NULL;
    LARGE_INTEGER Start = {{0}};
    HRESULT hr;

    hr = CreateStreamOnHGlobal(NULL, TRUE, &Stream);
    ok_hex(hr, S_OK);
    if (FAILED(hr))
        return NULL;
    hr = IStream_Write(Stream, Text, strlen(Text), NULL);
    ok_hex(hr, S_OK);
    hr = IStream_Seek(Stream, Start, STREAM_SEEK_SET, NULL);
    ok_hex(hr, S_OK);
    return Stream;
}

static void TestRequest(ICLRMetaHostPolicy *Policy, const char *Name, const char *Config,
                        const WCHAR *Requested, const WCHAR *ImageBuffer, HRESULT Expected)
{
    WCHAR Version[64], ImageVersion[64], Found[64];
    DWORD VersionLength = RTL_NUMBER_OF(Version), ImageLength = RTL_NUMBER_OF(ImageVersion);
    DWORD Length = RTL_NUMBER_OF(Found);
    ICLRRuntimeInfo *Info = NULL;
    IStream *Stream = Config ? CreateConfig(Config) : NULL;
    HRESULT hr;

    memset(Version, 0, sizeof(Version));
    if (Requested)
        lstrcpyW(Version, Requested);
    memset(ImageVersion, 0, sizeof(ImageVersion));
    lstrcpyW(ImageVersion, ImageBuffer);

    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream,
                                                Requested ? Version : NULL, Requested ? &VersionLength : NULL,
                                                ImageVersion, &ImageLength, NULL,
                                                &IID_ICLRRuntimeInfo, (void **)&Info);
    ok(hr == Expected, "%s: expected %08lx, got %08lx\n", Name, Expected, hr);
    if (SUCCEEDED(hr) && Info)
    {
        Found[0] = UNICODE_NULL;
        hr = ICLRRuntimeInfo_GetVersionString(Info, Found, &Length);
        ok(hr == S_OK, "%s: GetVersionString returned %08lx\n", Name, hr);
        ok(!lstrcmpW(Found, v4), "%s: got the runtime %S\n", Name, Found);
        ICLRRuntimeInfo_Release(Info);
    }
    if (Stream)
        IStream_Release(Stream);
}

START_TEST(RequestedRuntime)
{
    PFN_CLRCreateInstance pCLRCreateInstance;
    ICLRMetaHostPolicy *Policy = NULL;
    ICLRMetaHost *MetaHost = NULL;
    ICLRRuntimeInfo *Info = NULL;
    HMODULE Mscoree;
    HRESULT hr;

    Mscoree = LoadLibraryW(L"mscoree.dll");
    pCLRCreateInstance = Mscoree ? (PFN_CLRCreateInstance)GetProcAddress(Mscoree, "CLRCreateInstance") : NULL;
    if (!pCLRCreateInstance)
    {
        skip("CLRCreateInstance is not available\n");
        return;
    }

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ok_hex(hr, S_OK);

    hr = pCLRCreateInstance(&CLSID_CLRMetaHost, &IID_ICLRMetaHost, (void **)&MetaHost);
    if (SUCCEEDED(hr))
    {
        hr = ICLRMetaHost_GetRuntime(MetaHost, v4, &IID_ICLRRuntimeInfo, (void **)&Info);
        ICLRMetaHost_Release(MetaHost);
    }
    if (FAILED(hr))
    {
        skip("No runtime of version 4 is installed\n");
        CoUninitialize();
        return;
    }
    ICLRRuntimeInfo_Release(Info);

    hr = pCLRCreateInstance(&CLSID_CLRMetaHostPolicy, &IID_ICLRMetaHostPolicy, (void **)&Policy);
    ok_hex(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        TestRequest(Policy, "supportedRuntime", SupportedConfig, NULL, L"", S_OK);
        TestRequest(Policy, "requiredRuntime", RequiredConfig, NULL, L"", S_OK);
        TestRequest(Policy, "requiredRuntime, used image buffer", RequiredConfig, NULL, L"old", S_OK);
        TestRequest(Policy, "requested version", NULL, v4, L"", S_OK);
        TestRequest(Policy, "requested version, used image buffer", NULL, v4, L"old", S_OK);
        TestRequest(Policy, "nothing requested, version in image buffer", EmptyConfig, NULL, v4, CLR_E_SHIM_RUNTIME);
        ICLRMetaHostPolicy_Release(Policy);
    }

    CoUninitialize();
}
