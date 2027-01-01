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

#define CONFIG(Text) "<?xml version=\"1.0\"?><configuration>" Text "</configuration>"
#define SUPPORTED(Version) "<supportedRuntime version=\"" Version "\"/>"
#define REQUIRED(Version) "<requiredRuntime version=\"" Version "\"/>"
#define STARTUP(Text) CONFIG("<startup>" Text "</startup>")
#define LEGACY(Value, Text) CONFIG("<startup useLegacyV2RuntimeActivationPolicy=\"" Value "\">" Text "</startup>")

static const char SupportedConfig[] = STARTUP(SUPPORTED("v4.0.30319"));
static const char RequiredConfig[] = STARTUP(REQUIRED("v4.0.30319"));
static const char EmptyConfig[] = CONFIG("<startup/>");
static const char DamagedConfig[] = "<configuration><startup>" SUPPORTED("v4.0.30319");
static const char DamagedUnknownConfig[] = "<configuration><startup>" SUPPORTED("v9.9.9");
static const char DamagedLegacyConfig[] = "<configuration><startup useLegacyV2RuntimeActivationPolicy=\"true\">";

typedef enum { NoBinary, NativeBinary, ManagedBinary, MissingBinary } BINARY;

static const struct
{
    const char *Name;
    const char *Config;
    BINARY Binary;
    const WCHAR *Requested;
    HRESULT Result;
    DWORD ConfigFlags;
    BOOL Todo;
} Requests[] =
{
    { "supportedRuntime", SupportedConfig, NoBinary, L"", S_OK, 0 },
    { "supportedRuntime, no version buffer", SupportedConfig, NoBinary, NULL, S_OK, 0 },
    { "supportedRuntime, short version", STARTUP(SUPPORTED("v4.0")), NoBinary, L"", S_OK, 0 },
    { "requiredRuntime", RequiredConfig, NoBinary, L"", S_OK, 0 },
    { "requiredRuntime, no version buffer", RequiredConfig, NoBinary, NULL, S_OK, 0 },
    { "requiredRuntime, short version", STARTUP(REQUIRED("v4.0")), NoBinary, L"", S_OK, 0 },
    { "requiredRuntime, native binary", RequiredConfig, NativeBinary, L"", S_OK, 0 },
    { "requiredRuntime, managed binary", RequiredConfig, ManagedBinary, L"", S_OK, 0 },
    { "requiredRuntime, other version requested", RequiredConfig, NoBinary, L"v9.9.9", S_OK, 0 },
    { "the last requiredRuntime counts", STARTUP(REQUIRED("v9.9.9") REQUIRED("v4.0.30319")), NoBinary, L"", S_OK, 0 },
    { "requiredRuntime after an unknown supportedRuntime", STARTUP(SUPPORTED("v9.9.9") REQUIRED("v4.0.30319")), NoBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "requiredRuntime before an unknown supportedRuntime", STARTUP(REQUIRED("v4.0.30319") SUPPORTED("v9.9.9")), NoBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "supportedRuntime with an unknown requiredRuntime", STARTUP(SUPPORTED("v4.0.30319") REQUIRED("v9.9.9")), NoBinary, L"", S_OK, 0 },
    { "second supportedRuntime", STARTUP(SUPPORTED("v9.9.9") SUPPORTED("v4.0.30319")), NoBinary, L"", S_OK, 0 },
    { "unknown supportedRuntime, version requested", STARTUP(SUPPORTED("v9.9.9")), NoBinary, v4, CLR_E_SHIM_RUNTIME, 0 },
    { "unknown supportedRuntime, managed binary", STARTUP(SUPPORTED("v9.9.9")), ManagedBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "unknown requiredRuntime, version requested", STARTUP(REQUIRED("v9.9.9")), NoBinary, v4, CLR_E_SHIM_RUNTIME, 0 },
    { "unknown requiredRuntime, managed binary", STARTUP(REQUIRED("v9.9.9")), ManagedBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "requiredRuntime without a version, version requested", STARTUP("<requiredRuntime/>"), NoBinary, v4, S_OK, 0 },
    { "requiredRuntime without a version", STARTUP("<requiredRuntime/>"), NoBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "supportedRuntime without a version, managed binary", STARTUP("<supportedRuntime/>"), ManagedBinary, L"", CLR_E_SHIM_RUNTIME, 0, TRUE },
    { "supportedRuntime without a version, requiredRuntime", STARTUP("<supportedRuntime/>" REQUIRED("v4.0.30319")), NoBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "supportedRuntime without a version, version requested", STARTUP("<supportedRuntime/>"), NoBinary, v4, CLR_E_SHIM_RUNTIME, 0, TRUE },
    { "supportedRuntime without a version, then a known one", STARTUP("<supportedRuntime/>" SUPPORTED("v4.0.30319")), NoBinary, L"", S_OK, 0, TRUE },
    { "supportedRuntime, major version", STARTUP(SUPPORTED("v4")), NoBinary, v4, CLR_E_SHIM_RUNTIME, 0, TRUE },
    { "requiredRuntime, major version", STARTUP(REQUIRED("v4")), NoBinary, v4, CLR_E_SHIM_RUNTIME, 0, TRUE },
    { "supportedRuntime, build 0", STARTUP(SUPPORTED("v4.0.0")), NoBinary, L"", CLR_E_SHIM_RUNTIME, 0, TRUE },
    { "damaged configuration", DamagedConfig, NoBinary, L"", CLR_E_SHIM_RUNTIME, 0, TRUE },
    { "damaged configuration, version requested", DamagedUnknownConfig, NoBinary, v4, S_OK, 0 },
    { "damaged configuration, managed binary", DamagedUnknownConfig, ManagedBinary, L"", S_OK, 0 },
    { "damaged configuration, legacy policy", DamagedLegacyConfig, NoBinary, v4, S_OK, 0 },
    { "version requested", NULL, NoBinary, v4, S_OK, 0 },
    { "version requested, empty startup", EmptyConfig, NoBinary, v4, S_OK, 0 },
    { "version requested, native binary", EmptyConfig, NativeBinary, v4, S_OK, 0 },
    { "short version requested", NULL, NoBinary, L"v4.0", CLR_E_SHIM_RUNTIME, 0 },
    { "unknown version requested, managed binary", EmptyConfig, ManagedBinary, L"v9.9.9", CLR_E_SHIM_RUNTIME, 0 },
    { "nothing requested", NULL, NoBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "nothing requested, empty startup", EmptyConfig, NoBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "nothing requested, native binary", EmptyConfig, NativeBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "nothing requested, missing binary", EmptyConfig, MissingBinary, L"", CLR_E_SHIM_RUNTIME, 0 },
    { "managed binary", EmptyConfig, ManagedBinary, L"", S_OK, 0 },
    { "managed binary, no version buffer", EmptyConfig, ManagedBinary, NULL, S_OK, 0 },
    { "legacy policy", LEGACY("true", SUPPORTED("v4.0.30319")), NoBinary, L"", S_OK, METAHOST_CONFIG_FLAGS_LEGACY_V2_ACTIVATION_POLICY_TRUE },
    { "legacy policy, requiredRuntime", LEGACY("true", REQUIRED("v4.0.30319")), NoBinary, L"", S_OK, METAHOST_CONFIG_FLAGS_LEGACY_V2_ACTIVATION_POLICY_TRUE },
    { "legacy policy, upper case", LEGACY("TRUE", SUPPORTED("v4.0.30319")), NoBinary, L"", S_OK, METAHOST_CONFIG_FLAGS_LEGACY_V2_ACTIVATION_POLICY_TRUE },
    { "legacy policy, number", LEGACY("1", SUPPORTED("v4.0.30319")), NoBinary, L"", S_OK, METAHOST_CONFIG_FLAGS_LEGACY_V2_ACTIVATION_POLICY_UNSET },
    { "legacy policy, managed binary", LEGACY("true", ""), ManagedBinary, L"", S_OK, METAHOST_CONFIG_FLAGS_LEGACY_V2_ACTIVATION_POLICY_TRUE },
    { "legacy policy off", LEGACY("false", SUPPORTED("v4.0.30319")), NoBinary, L"", S_OK, METAHOST_CONFIG_FLAGS_LEGACY_V2_ACTIVATION_POLICY_FALSE },
};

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

static WCHAR NativePath[MAX_PATH], ManagedPath[MAX_PATH];

static void TestRequest(ICLRMetaHostPolicy *Policy, unsigned int Index)
{
    static const WCHAR Untouched[] = L"untouched";
    const char *Name = Requests[Index].Name;
    const WCHAR *Requested = Requests[Index].Requested;
    const WCHAR *Binary = NULL;
    WCHAR Version[64], ImageVersion[64], Found[64];
    DWORD VersionLength = RTL_NUMBER_OF(Version), ImageLength = RTL_NUMBER_OF(ImageVersion);
    DWORD Length = RTL_NUMBER_OF(Found), ConfigFlags = 0xCCCC;
    ICLRRuntimeInfo *Info = NULL;
    IStream *Stream = Requests[Index].Config ? CreateConfig(Requests[Index].Config) : NULL;
    HRESULT hr;

    if (Requests[Index].Binary == NativeBinary)
        Binary = NativePath;
    else if (Requests[Index].Binary == ManagedBinary)
        Binary = ManagedPath;
    else if (Requests[Index].Binary == MissingBinary)
        Binary = L"C:\\missing\\missing.exe";

    lstrcpyW(Version, Requested ? Requested : L"");
    lstrcpyW(ImageVersion, Untouched);

    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, Binary, Stream,
                                                Requested ? Version : NULL, Requested ? &VersionLength : NULL,
                                                ImageVersion, &ImageLength, &ConfigFlags,
                                                &IID_ICLRRuntimeInfo, (void **)&Info);
    todo_if(Requests[Index].Todo && is_reactos())
        ok(hr == Requests[Index].Result, "%s: expected %08lx, got %08lx\n", Name, Requests[Index].Result, hr);
    if (hr != Requests[Index].Result)
    {
        if (Info)
            ICLRRuntimeInfo_Release(Info);
        if (Stream)
            IStream_Release(Stream);
        return;
    }
    if (SUCCEEDED(hr) && Info)
    {
        Found[0] = UNICODE_NULL;
        hr = ICLRRuntimeInfo_GetVersionString(Info, Found, &Length);
        ok(hr == S_OK, "%s: GetVersionString returned %08lx\n", Name, hr);
        ok(!lstrcmpW(Found, v4), "%s: got the runtime %S\n", Name, Found);
        ICLRRuntimeInfo_Release(Info);
        if (Requested)
        {
            ok(!lstrcmpW(Version, v4), "%s: got the version %S\n", Name, Version);
            ok(VersionLength == RTL_NUMBER_OF(v4), "%s: got the version length %lu\n", Name, VersionLength);
        }
        ok(!ImageVersion[0], "%s: got the image version %S\n", Name, ImageVersion);
        ok(ImageLength == 1, "%s: got the image version length %lu\n", Name, ImageLength);
        ok(ConfigFlags == Requests[Index].ConfigFlags, "%s: got the flags %lx\n", Name, ConfigFlags);
    }
    else
    {
        ok(!lstrcmpW(Version, Requested ? Requested : L""), "%s: version changed to %S\n", Name, Version);
        ok(VersionLength == RTL_NUMBER_OF(Version), "%s: version length changed to %lu\n", Name, VersionLength);
        ok(!lstrcmpW(ImageVersion, Untouched), "%s: image version changed to %S\n", Name, ImageVersion);
        ok(ImageLength == RTL_NUMBER_OF(ImageVersion), "%s: image version length changed to %lu\n", Name, ImageLength);
        ok(ConfigFlags == 0xCCCC, "%s: flags changed to %lx\n", Name, ConfigFlags);
    }
    if (Stream)
        IStream_Release(Stream);
}

static void TestBuffers(ICLRMetaHostPolicy *Policy)
{
    WCHAR Version[64], ImageVersion[64];
    DWORD VersionLength, ImageLength;
    ICLRRuntimeInfo *Info;
    IStream *Stream;
    HRESULT hr;

    Stream = CreateConfig(SupportedConfig);
    lstrcpyW(Version, L"");
    lstrcpyW(ImageVersion, L"untouched");
    VersionLength = RTL_NUMBER_OF(v4) - 1;
    ImageLength = RTL_NUMBER_OF(ImageVersion);
    Info = NULL;
    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream, Version, &VersionLength,
                                                ImageVersion, &ImageLength, NULL, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    ok(Info == NULL, "got a runtime with a small version buffer\n");
    ok(VersionLength == RTL_NUMBER_OF(v4), "got the length %lu\n", VersionLength);
    ok(!Version[0], "version changed to %S\n", Version);
    ok(!lstrcmpW(ImageVersion, L"untouched"), "image version changed to %S\n", ImageVersion);
    IStream_Release(Stream);

    Stream = CreateConfig(SupportedConfig);
    VersionLength = RTL_NUMBER_OF(v4);
    ImageLength = 1;
    Info = NULL;
    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream, Version, &VersionLength,
                                                ImageVersion, &ImageLength, NULL, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, S_OK);
    ok(!lstrcmpW(Version, v4), "got the version %S\n", Version);
    ok(!ImageVersion[0], "got the image version %S\n", ImageVersion);
    if (Info)
        ICLRRuntimeInfo_Release(Info);
    IStream_Release(Stream);

    Stream = CreateConfig(SupportedConfig);
    lstrcpyW(Version, L"");
    lstrcpyW(ImageVersion, L"untouched");
    VersionLength = RTL_NUMBER_OF(Version);
    ImageLength = 0;
    Info = NULL;
    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream, Version, &VersionLength,
                                                ImageVersion, &ImageLength, NULL, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    ok(Info == NULL, "got a runtime with a small image version buffer\n");
    ok(!lstrcmpW(Version, v4), "got the version %S\n", Version);
    ok(VersionLength == RTL_NUMBER_OF(v4), "got the version length %lu\n", VersionLength);
    ok(!lstrcmpW(ImageVersion, L"untouched"), "image version changed to %S\n", ImageVersion);
    ok(ImageLength == 1, "got the image version length %lu\n", ImageLength);
    IStream_Release(Stream);

    Stream = CreateConfig(SupportedConfig);
    VersionLength = ImageLength = 0;
    Info = NULL;
    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream, NULL, &VersionLength,
                                                NULL, &ImageLength, NULL, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, S_OK);
    ok(VersionLength == RTL_NUMBER_OF(v4), "got the version length %lu\n", VersionLength);
    ok(ImageLength == 1, "got the image version length %lu\n", ImageLength);
    if (Info)
        ICLRRuntimeInfo_Release(Info);
    IStream_Release(Stream);

    Stream = CreateConfig(SupportedConfig);
    Version[0] = UNICODE_NULL;
    Info = NULL;
    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream, Version, NULL,
                                                NULL, NULL, NULL, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, E_POINTER);
    ok(!Version[0], "version changed to %S\n", Version);
    IStream_Release(Stream);

    Stream = CreateConfig(SupportedConfig);
    lstrcpyW(ImageVersion, L"untouched");
    Info = NULL;
    hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, 0, NULL, Stream, NULL, NULL,
                                                ImageVersion, NULL, NULL, &IID_ICLRRuntimeInfo, (void **)&Info);
    ok_hex(hr, E_POINTER);
    ok(!lstrcmpW(ImageVersion, L"untouched"), "image version changed to %S\n", ImageVersion);
    IStream_Release(Stream);
}

static void TestMissingRuntimes(ICLRMetaHostPolicy *Policy)
{
    static const struct
    {
        const char *Name;
        const char *Config;
    } Configs[] =
    {
        { "supportedRuntime v9.9.9", STARTUP(SUPPORTED("v9.9.9")) },
        { "supportedRuntime v3.5", STARTUP(SUPPORTED("v3.5")) },
        { "requiredRuntime v9.9.9", STARTUP(REQUIRED("v9.9.9")) },
    };
    static const DWORD Flags[] = { 0, METAHOST_POLICY_APPLY_UPGRADE_POLICY };
    unsigned int i, j, k;

    for (i = 0; i < RTL_NUMBER_OF(Configs); i++)
    {
        for (j = 0; j < RTL_NUMBER_OF(Flags); j++)
        {
            for (k = 0; k < 2; k++)
            {
                IStream *Stream = CreateConfig(Configs[i].Config);
                ICLRRuntimeInfo *Info = NULL;
                HRESULT hr;

                hr = ICLRMetaHostPolicy_GetRequestedRuntime(Policy, Flags[j], k ? ManagedPath : NULL, Stream,
                                                            NULL, NULL, NULL, NULL, NULL,
                                                            &IID_ICLRRuntimeInfo, (void **)&Info);
                ok(hr == CLR_E_SHIM_RUNTIME, "%s, flags %lx, %s: got %08lx\n", Configs[i].Name, Flags[j],
                   k ? "managed binary" : "no binary", hr);
                if (Info)
                    ICLRRuntimeInfo_Release(Info);
                IStream_Release(Stream);
            }
        }
    }
}

START_TEST(RequestedRuntime)
{
    PFN_CLRCreateInstance pCLRCreateInstance;
    ICLRMetaHostPolicy *Policy = NULL;
    ICLRMetaHost *MetaHost = NULL;
    ICLRRuntimeInfo *Info = NULL;
    DWORD Length = RTL_NUMBER_OF(ManagedPath);
    unsigned int i;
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
    hr = ICLRRuntimeInfo_GetRuntimeDirectory(Info, ManagedPath, &Length);
    ok_hex(hr, S_OK);
    lstrcatW(ManagedPath, L"mscorlib.dll");
    GetModuleFileNameW(NULL, NativePath, RTL_NUMBER_OF(NativePath));
    ICLRRuntimeInfo_Release(Info);

    hr = pCLRCreateInstance(&CLSID_CLRMetaHostPolicy, &IID_ICLRMetaHostPolicy, (void **)&Policy);
    ok_hex(hr, S_OK);
    if (SUCCEEDED(hr))
    {
        for (i = 0; i < RTL_NUMBER_OF(Requests); i++)
            TestRequest(Policy, i);
        TestBuffers(Policy);
        TestMissingRuntimes(Policy);
        ICLRMetaHostPolicy_Release(Policy);
    }

    CoUninitialize();
}
