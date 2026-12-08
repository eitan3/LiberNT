/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     CLSID_HTMLDocument IPersistMoniker class id and current moniker, IPersistStreamInit stream reads
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#define COBJMACROS
#define CONST_VTABLE
#include <apitest.h>
#include <objbase.h>
#include <ocidl.h>
#include <urlmon.h>
#include <mshtml.h>

static const CHAR FilePage[] = "<html><head><title>moniker</title></head><body>moniker</body></html>";
static const CHAR StreamPage[] = "<html><head><title>stream</title></head><body>stream</body></html>";

static ULONG StreamReads;
static ULONG StreamDirtyCounts;

static HRESULT WINAPI Stream_QueryInterface(IStream *This, REFIID Iid, void **Object)
{
    if (IsEqualIID(Iid, &IID_IUnknown) || IsEqualIID(Iid, &IID_ISequentialStream) || IsEqualIID(Iid, &IID_IStream))
    {
        *Object = This;
        return S_OK;
    }
    *Object = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI Stream_AddRef(IStream *This)
{
    return 2;
}

static ULONG WINAPI Stream_Release(IStream *This)
{
    return 1;
}

static HRESULT WINAPI Stream_Read(IStream *This, void *Buffer, ULONG Size, ULONG *Read)
{
    StreamReads++;
    if (!Read)
        return E_POINTER;
    if (*Read)
        StreamDirtyCounts++;
    if (StreamReads > 2)
        return E_FAIL;
    if (StreamReads == 2)
        return S_FALSE;
    if (Size < sizeof(StreamPage) - 1)
        return E_FAIL;
    memcpy(Buffer, StreamPage, sizeof(StreamPage) - 1);
    *Read = sizeof(StreamPage) - 1;
    return S_OK;
}

static HRESULT WINAPI Stream_Write(IStream *This, const void *Buffer, ULONG Size, ULONG *Written)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_Seek(IStream *This, LARGE_INTEGER Move, DWORD Origin, ULARGE_INTEGER *Position)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_SetSize(IStream *This, ULARGE_INTEGER Size)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_CopyTo(IStream *This, IStream *Target, ULARGE_INTEGER Size, ULARGE_INTEGER *Read,
                                    ULARGE_INTEGER *Written)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_Commit(IStream *This, DWORD Flags)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_Revert(IStream *This)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_LockRegion(IStream *This, ULARGE_INTEGER Offset, ULARGE_INTEGER Size, DWORD Type)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_UnlockRegion(IStream *This, ULARGE_INTEGER Offset, ULARGE_INTEGER Size, DWORD Type)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_Stat(IStream *This, STATSTG *Stat, DWORD Flags)
{
    return E_NOTIMPL;
}

static HRESULT WINAPI Stream_Clone(IStream *This, IStream **Clone)
{
    return E_NOTIMPL;
}

static const IStreamVtbl StreamVtbl = {
    Stream_QueryInterface, Stream_AddRef, Stream_Release, Stream_Read, Stream_Write, Stream_Seek,
    Stream_SetSize, Stream_CopyTo, Stream_Commit, Stream_Revert, Stream_LockRegion, Stream_UnlockRegion,
    Stream_Stat, Stream_Clone
};

static IStream EndStream = { &StreamVtbl };

static VOID CheckMonikerName(IPersistMoniker *Persist, LPCWSTR Expected, PCSTR What)
{
    IMoniker *Moniker = NULL;
    LPOLESTR Name = NULL;
    HRESULT hr;

    hr = IPersistMoniker_GetCurMoniker(Persist, &Moniker);
    ok(hr == S_OK, "%s: GetCurMoniker returned %08lx\n", What, hr);
    if (FAILED(hr) || !Moniker)
        return;
    hr = IMoniker_GetDisplayName(Moniker, NULL, NULL, &Name);
    ok(hr == S_OK, "%s: GetDisplayName returned %08lx\n", What, hr);
    if (SUCCEEDED(hr))
        ok(!lstrcmpW(Name, Expected), "%s: moniker is %ls, expected %ls\n", What, Name, Expected);
    CoTaskMemFree(Name);
    IMoniker_Release(Moniker);
}

static IMoniker *CreatePageMoniker(WCHAR *Path, DWORD Size)
{
    WCHAR Url[MAX_PATH + 16];
    IMoniker *Moniker = NULL;
    HANDLE File;
    DWORD Written;
    HRESULT hr;

    GetTempPathW(Size, Path);
    lstrcatW(Path, L"lntweb_persist.htm");
    File = CreateFileW(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    ok(File != INVALID_HANDLE_VALUE, "CreateFile failed: %lu\n", GetLastError());
    if (File == INVALID_HANDLE_VALUE)
        return NULL;
    WriteFile(File, FilePage, sizeof(FilePage) - 1, &Written, NULL);
    CloseHandle(File);
    lstrcpyW(Url, L"file:///");
    lstrcatW(Url, Path);
    hr = CreateURLMoniker(NULL, Url, &Moniker);
    ok(hr == S_OK, "CreateURLMoniker returned %08lx\n", hr);
    return Moniker;
}

START_TEST(DocumentPersistMoniker)
{
    IPersistMoniker *Persist = NULL;
    IPersistStreamInit *StreamInit = NULL;
    IMoniker *Moniker = (IMoniker *)(ULONG_PTR)0xdeadbeef, *FileMoniker, *Current = NULL;
    WCHAR Path[MAX_PATH];
    CLSID Clsid;
    HRESULT hr;

    hr = OleInitialize(NULL);
    ok(hr == S_OK, "OleInitialize returned %08lx\n", hr);
    hr = CoCreateInstance(&CLSID_HTMLDocument, NULL, CLSCTX_INPROC_SERVER, &IID_IPersistMoniker, (VOID **)&Persist);
    ok(hr == S_OK, "CoCreateInstance(CLSID_HTMLDocument) returned %08lx\n", hr);
    if (FAILED(hr))
        goto Uninit;

    hr = IPersistMoniker_GetClassID(Persist, NULL);
    ok(hr == E_INVALIDARG, "GetClassID(NULL) returned %08lx\n", hr);
    hr = IPersistMoniker_GetClassID(Persist, &Clsid);
    ok(hr == S_OK, "GetClassID returned %08lx\n", hr);
    ok(IsEqualCLSID(&Clsid, &CLSID_HTMLDocument), "GetClassID gave another class\n");

    hr = IPersistMoniker_GetCurMoniker(Persist, &Moniker);
    ok(hr == E_UNEXPECTED, "GetCurMoniker before any load returned %08lx\n", hr);
    ok(Moniker == (IMoniker *)(ULONG_PTR)0xdeadbeef, "GetCurMoniker before any load set the moniker to %p\n", Moniker);

    hr = IPersistMoniker_QueryInterface(Persist, &IID_IPersistStreamInit, (VOID **)&StreamInit);
    ok(hr == S_OK, "QueryInterface(IPersistStreamInit) returned %08lx\n", hr);
    if (StreamInit)
    {
        hr = IPersistStreamInit_InitNew(StreamInit);
        ok(hr == S_OK, "InitNew returned %08lx\n", hr);
        CheckMonikerName(Persist, L"about:blank", "after InitNew");
    }

    FileMoniker = CreatePageMoniker(Path, ARRAYSIZE(Path));
    if (FileMoniker)
    {
        hr = IPersistMoniker_Load(Persist, FALSE, FileMoniker, NULL, 0);
        ok(hr == S_OK, "Load(moniker) returned %08lx\n", hr);
        hr = IPersistMoniker_GetCurMoniker(Persist, &Current);
        ok(hr == S_OK, "GetCurMoniker after Load(moniker) returned %08lx\n", hr);
        ok(Current == FileMoniker, "GetCurMoniker gave %p, the loaded moniker is %p\n", Current, FileMoniker);
        if (Current)
            IMoniker_Release(Current);
        IMoniker_Release(FileMoniker);
        DeleteFileW(Path);
    }

    if (StreamInit)
        IPersistStreamInit_Release(StreamInit);
    IPersistMoniker_Release(Persist);
Uninit:
    OleUninitialize();
}

START_TEST(DocumentUnloaded)
{
    IHTMLDocument2 *Document = NULL;
    IHTMLDocument3 *Document3 = NULL;
    IHTMLElement *Element = (IHTMLElement *)(ULONG_PTR)0xdeadbeef;
    BSTR Title = NULL;
    HRESULT hr;

    hr = OleInitialize(NULL);
    ok(hr == S_OK, "OleInitialize returned %08lx\n", hr);
    hr = CoCreateInstance(&CLSID_HTMLDocument, NULL, CLSCTX_INPROC_SERVER, &IID_IHTMLDocument2, (VOID **)&Document);
    ok(hr == S_OK, "CoCreateInstance(CLSID_HTMLDocument) returned %08lx\n", hr);
    if (FAILED(hr))
        goto Uninit;

    hr = IHTMLDocument2_get_title(Document, &Title);
    ok(hr == S_OK && Title && !*Title, "get_title returned %08lx \"%ls\"\n", hr, Title ? Title : L"(null)");
    SysFreeString(Title);
    hr = IHTMLDocument2_QueryInterface(Document, &IID_IHTMLDocument3, (VOID **)&Document3);
    ok(hr == S_OK, "QueryInterface(IHTMLDocument3) returned %08lx\n", hr);
    if (Document3)
    {
        hr = IHTMLDocument3_get_documentElement(Document3, &Element);
        ok(hr == S_OK, "get_documentElement returned %08lx\n", hr);
        ok(Element == NULL, "a document that was never loaded has the root element %p\n", Element);
        if (SUCCEEDED(hr) && Element)
            IHTMLElement_Release(Element);
        IHTMLDocument3_Release(Document3);
    }
    IHTMLDocument2_Release(Document);
Uninit:
    OleUninitialize();
}

START_TEST(DocumentStreamRead)
{
    IPersistStreamInit *Persist = NULL;
    IHTMLDocument2 *Document = NULL;
    HRESULT hr;

    hr = OleInitialize(NULL);
    ok(hr == S_OK, "OleInitialize returned %08lx\n", hr);
    hr = CoCreateInstance(&CLSID_HTMLDocument, NULL, CLSCTX_INPROC_SERVER, &IID_IHTMLDocument2, (VOID **)&Document);
    ok(hr == S_OK, "CoCreateInstance(CLSID_HTMLDocument) returned %08lx\n", hr);
    if (FAILED(hr))
        goto Uninit;
    hr = IHTMLDocument2_QueryInterface(Document, &IID_IPersistStreamInit, (VOID **)&Persist);
    ok(hr == S_OK, "QueryInterface(IPersistStreamInit) returned %08lx\n", hr);
    if (Persist)
    {
        StreamReads = 0;
        StreamDirtyCounts = 0;
        hr = IPersistStreamInit_Load(Persist, &EndStream);
        ok(hr == S_OK, "Load returned %08lx\n", hr);
        /* Wine htmldoc.c Stream_Read: every read starts with a zero count and S_FALSE ends the stream */
        ok(StreamReads == 2, "the stream was read %lu times\n", StreamReads);
        ok(StreamDirtyCounts == 0, "%lu reads started with a nonzero count\n", StreamDirtyCounts);
        IPersistStreamInit_Release(Persist);
    }
    IHTMLDocument2_Release(Document);
Uninit:
    OleUninitialize();
}
