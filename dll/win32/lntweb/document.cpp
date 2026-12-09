/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     HTML document object for OLE hosts, backed by the web view
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "lntwebp.h"

#include <ole2.h>
#include <olectl.h>
#include <ocidl.h>
#include <docobj.h>
#include <mshtml.h>
#include <mshtmhst.h>
#include <mshtmcid.h>
#include <mshtmdid.h>
#include <urlmon.h>
#include <wininet.h>
#include <servprov.h>
#include <objsafe.h>
#include <hlink.h>
#include <dispex.h>
#include <perhist.h>
#include <idispids.h>
#include <activscp.h>
#include <shlguid.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <exdisp.h>
#include <shdeprecated.h>
#include <docobjectservice.h>
#include <htiframe.h>
#include <mimeole.h>
#include <msxml2.h>
#include <exdispid.h>
#include <algorithm>
#include <cassert>
#include <cfloat>
#include <type_traits>
#include <cstdio>
#include <functional>

extern "C" ULONG __cdecl DbgPrintEx(ULONG ComponentId, ULONG Level, PCSTR Format, ...);

static void
Trace(const std::string &Text)
{
    static LONG Serial = -1;

    OutputDebugStringA(("lntweb: " + Text + "\n").c_str());
    if (Serial < 0)
        Serial = GetEnvironmentVariableA("LNTWEB_SERIAL", nullptr, 0) ? 1 : 0;
    if (Serial)
        DbgPrintEx(101, 0, "WMOUT T %lu %s\n", GetCurrentThreadId(), Text.substr(0, 160).c_str());
}

static std::string
GuidText(REFGUID Guid)
{
    WCHAR Text[40];

    StringFromGUID2(Guid, Text, 40);
    std::string Result;
    for (const WCHAR *p = Text; *p; p++)
        Result += (char)*p;
    return Result;
}

#define LNTWEB_TRACE_NOTIMPL() Trace(std::string("E_NOTIMPL ") + __PRETTY_FUNCTION__)

#include "bridges.h"
#include "markup.h"
#include "plugin.h"
#include "scripthost.h"
#include "secmgr.h"

#define LNTWEB_DOCUMENT_CLASS L"Internet Explorer_Hidden"
#define LNTWEB_FRAME_CLASS L"LiberNTWebDocumentFrame"
#define LNTWEB_DOCUMENT_PROP L"LiberNTWebDocument"
#define WM_LNTWEB_START (WM_APP + 0x110)
#define WM_LNTWEB_WRITTEN (WM_APP + 0x111)
#define WM_LNTWEB_SCROLLTO (WM_APP + 0x112)
#define WM_LNTWEB_PROGRESS (WM_APP + 0x113)
#define WM_LNTWEB_DOWNLOADING (WM_APP + 0x114)
#define WM_LNTWEB_DESIGNMODE (WM_APP + 0x115)
#define WM_LNTWEB_SCRIPTURL (WM_APP + 0x116)
#define WM_LNTWEB_LOADNAVIGATE (WM_APP + 0x120)
#define WM_LNTWEB_REFRESH (WM_APP + 0x121)
#define LNTWEB_UPDATE_TIMER 0x1000
#define LNTWEB_UPDATE_UI 0x1
#define LNTWEB_UPDATE_TITLE 0x2
#define DOCHOST_DOCCANNAVIGATE 0
#define LNTWEB_MESSAGE_BOX_TITLE 2213
#define LNTWEB_VIEW_STATE 0x5356544cu
#define LNTWEB_DISPID_BASE 0x60000000
#define LNTWEB_DISPID_FOREIGN 0x50000000
#define LNTWEB_BLANK "<html><head></head><body></body></html>"

namespace lntweb
{

static const GUID IID_LntWebObject = { 0x7d3c5a8e, 0x4b2f, 0x4e61, { 0x9a, 0x1d, 0x3e, 0x5b, 0x7c, 0x20, 0x91, 0x4f } };
static const GUID IID_LntWebCallback = { 0x2f6b8c41, 0x9e07, 0x4d5a, { 0xb3, 0x6e, 0x51, 0x0c, 0x8d, 0x27, 0xa4, 0x93 } };
static const CLSID CLSID_XmlDocument = { 0xf6d90f11, 0x9c73, 0x11d3, { 0xb3, 0x2e, 0x00, 0xc0, 0x4f, 0x99, 0x0b, 0xb4 } };
static const GUID CGID_DocHostCmdPriv = { 0x000214d4, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

static HRESULT GetAmbient(IOleClientSite *Site, DISPID Id, VARIANT *Value);

#include "bridges.inc"
#include "delegates.inc"

static std::string
Quote(const std::string &Text)
{
    std::string Result = "\"";

    for (unsigned char Character : Text)
    {
        switch (Character)
        {
            case '"':
                Result += "\\\"";
                break;
            case '\\':
                Result += "\\\\";
                break;
            case '\n':
                Result += "\\n";
                break;
            case '\r':
                Result += "\\r";
                break;
            case '\t':
                Result += "\\t";
                break;
            default:
                if (Character < 0x20)
                {
                    char Escape[8];
                    snprintf(Escape, sizeof(Escape), "\\u%04x", Character);
                    Result += Escape;
                }
                else
                {
                    Result += (char)Character;
                }
        }
    }
    return Result + "\"";
}

static std::string
NumberLiteral(double Value)
{
    char Text[32];

    if (Value != Value)
        return "NaN";
    if (Value > DBL_MAX || Value < -DBL_MAX)
        return Value < 0 ? "-Infinity" : "Infinity";
    snprintf(Text, sizeof(Text), "%.17g", Value);
    return Text;
}

static BSTR
ToBstr(const std::string &Text)
{
    std::wstring Wide = Utf8ToWide(Text);

    return SysAllocStringLen(Wide.data(), (UINT)Wide.size());
}

static std::string
MimeDisplayName(PCWSTR ContentType)
{
    WCHAR Extension[64], Name[256];
    DWORD Size = sizeof(Extension), Length = ARRAYSIZE(Name);
    std::wstring Key = L"MIME\\Database\\Content Type\\";

    Key += ContentType;
    if (RegGetValueW(HKEY_CLASSES_ROOT, Key.c_str(), L"Extension", RRF_RT_REG_SZ, nullptr, Extension, &Size) != ERROR_SUCCESS)
        return std::string();
    if (!_wcsicmp(Extension, L".html"))
        wcscpy(Extension, L".htm");
    if (FAILED(AssocQueryStringW(ASSOCF_NOTRUNCATE, ASSOCSTR_FRIENDLYDOCNAME, Extension, nullptr, Name, &Length)) || !Length)
        return std::string();
    return WideToUtf8(Name);
}

class FetchCallback final : public IBindStatusCallback
{
public:
    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (Iid == IID_IUnknown || Iid == IID_IBindStatusCallback)
        {
            *Object = static_cast<IBindStatusCallback *>(this);
            AddRef();
            return S_OK;
        }
        *Object = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);
        assert(Refs >= 0);
        if (!Refs)
            delete this;
        return Refs;
    }
    STDMETHODIMP OnStartBinding(DWORD, IBinding *) override { return S_OK; }
    STDMETHODIMP GetPriority(LONG *) override { return E_NOTIMPL; }
    STDMETHODIMP OnLowResource(DWORD) override { return S_OK; }
    STDMETHODIMP OnProgress(ULONG, ULONG, ULONG, LPCWSTR) override { return S_OK; }
    STDMETHODIMP OnStopBinding(HRESULT Status, LPCWSTR) override
    {
        m_Status = Status;
        m_Done = true;
        return S_OK;
    }
    STDMETHODIMP GetBindInfo(DWORD *Flags, BINDINFO *Info) override
    {
        ULONG Size;

        if (!Flags || !Info)
            return E_INVALIDARG;
        *Flags = BINDF_ASYNCHRONOUS | BINDF_ASYNCSTORAGE | BINDF_PULLDATA;
        Size = Info->cbSize;
        ZeroMemory(Info, Size);
        Info->cbSize = Size;
        Info->dwBindVerb = BINDVERB_GET;
        Info->dwOptions = BINDINFO_OPTIONS_USE_IE_ENCODING;
        return S_OK;
    }
    STDMETHODIMP OnDataAvailable(DWORD, DWORD, FORMATETC *, STGMEDIUM *Medium) override
    {
        char Buffer[16384];
        ULONG Read;
        HRESULT hr;

        if (!Medium || Medium->tymed != TYMED_ISTREAM || !Medium->pstm)
            return S_OK;
        do
        {
            Read = 0;
            hr = Medium->pstm->Read(Buffer, sizeof(Buffer), &Read);
            m_Content.append(Buffer, Read);
        } while (hr == S_OK && Read);
        return S_OK;
    }
    STDMETHODIMP OnObjectAvailable(REFIID, IUnknown *) override { return S_OK; }

    bool m_Done = false;
    HRESULT m_Status = E_FAIL;
    std::string m_Content;

private:
    LONG m_Refs = 1;
};

static std::string DecodeText(const std::string &Data);

static BOOL
FetchResource(const std::wstring &Url, PSTR *Data, SIZE_T *Length)
{
    std::wstring Path = Url.substr(6), Module, Type, Name;
    size_t Slash = Path.rfind(L'/');
    HMODULE Library;
    HRSRC Resource;
    HGLOBAL Loaded;
    DWORD Size;
    const void *Bytes;

    if (Slash == std::wstring::npos)
        return FALSE;
    Name = Path.substr(Slash + 1);
    Module = Path.substr(0, Slash);
    Slash = Module.rfind(L'/');
    if (Slash != std::wstring::npos)
    {
        Type = Module.substr(Slash + 1);
        Module = Module.substr(0, Slash);
    }
    if (Module.empty() || Name.empty())
        return FALSE;
    Library = LoadLibraryExW(Module.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (!Library)
        return FALSE;
    Resource = FindResourceW(Library, Name.c_str(), Type.empty() ? MAKEINTRESOURCEW(23) : Type.c_str());
    Loaded = Resource ? LoadResource(Library, Resource) : nullptr;
    Bytes = Loaded ? LockResource(Loaded) : nullptr;
    Size = Resource ? SizeofResource(Library, Resource) : 0;
    std::string Text = Bytes ? std::string((const char *)Bytes, Size) : std::string();
    if (Bytes && Type.empty())
        Text = DecodeText(Text);
    *Data = Bytes ? (PSTR)HeapAlloc(GetProcessHeap(), 0, Text.size() + 1) : nullptr;
    if (*Data)
    {
        memcpy(*Data, Text.data(), Text.size());
        (*Data)[Text.size()] = '\0';
        *Length = Text.size();
    }
    FreeLibrary(Library);
    return *Data != nullptr;
}

static BOOL CALLBACK
FetchUrl(PVOID, PCSTR Url, PSTR *Data, SIZE_T *Length)
{
    FetchCallback *Callback;
    if (!_strnicmp(Url, "res://", 6))
        return FetchResource(Utf8ToWide(Url), Data, Length);
    IMoniker *Moniker = nullptr;
    IBindCtx *Context = nullptr;
    IStream *Stream = nullptr;
    std::wstring Wide = Utf8ToWide(Url);
    HRESULT hr;
    MSG Message;
    BOOL Fetched = FALSE;

    Callback = new (std::nothrow) FetchCallback;
    if (!Callback)
        return FALSE;
    hr = CreateURLMonikerEx(nullptr, Wide.c_str(), &Moniker, URL_MK_UNIFORM);
    if (SUCCEEDED(hr))
        hr = CreateAsyncBindCtx(0, Callback, nullptr, &Context);
    if (SUCCEEDED(hr))
        hr = Moniker->BindToStorage(Context, nullptr, IID_IStream, (void **)&Stream);
    if (SUCCEEDED(hr))
    {
        while (!Callback->m_Done)
        {
            if (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            else
                MsgWaitForMultipleObjects(0, nullptr, FALSE, INFINITE, QS_ALLINPUT);
        }
        hr = Callback->m_Status;
    }
    if (Stream)
        Stream->Release();
    if (Context)
    {
        RevokeBindStatusCallback(Context, Callback);
        Context->Release();
    }
    if (Moniker)
        Moniker->Release();
    if (SUCCEEDED(hr))
    {
        *Data = (PSTR)HeapAlloc(GetProcessHeap(), 0, Callback->m_Content.size() + 1);
        if (*Data)
        {
            memcpy(*Data, Callback->m_Content.data(), Callback->m_Content.size());
            (*Data)[Callback->m_Content.size()] = '\0';
            *Length = Callback->m_Content.size();
            Fetched = TRUE;
        }
    }
    Callback->Release();
    return Fetched;
}

static VOID CALLBACK
FreeData(PVOID, PSTR Data)
{
    HeapFree(GetProcessHeap(), 0, Data);
}

static PSTR
HeapCopy(const std::string &Text)
{
    PSTR Copy = (PSTR)HeapAlloc(GetProcessHeap(), 0, Text.size() + 1);

    if (Copy)
    {
        memcpy(Copy, Text.data(), Text.size());
        Copy[Text.size()] = 0;
    }
    return Copy;
}

class RequestCallback final : public IBindStatusCallback, public IHttpNegotiate
{
public:
    RequestCallback(PCSTR Method, PCSTR Headers, PCSTR Body, SIZE_T BodyLength)
        : m_Method(Method), m_Headers(Headers ? Headers : ""), m_HasBody(Body != nullptr),
          m_Body(Body ? std::string(Body, BodyLength) : std::string())
    {
    }

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (Iid == IID_IUnknown || Iid == IID_IBindStatusCallback)
            *Object = static_cast<IBindStatusCallback *>(this);
        else if (Iid == IID_IHttpNegotiate)
            *Object = static_cast<IHttpNegotiate *>(this);
        else
        {
            *Object = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);
        assert(Refs >= 0);
        if (!Refs)
            delete this;
        return Refs;
    }
    STDMETHODIMP OnStartBinding(DWORD, IBinding *) override { return S_OK; }
    STDMETHODIMP GetPriority(LONG *) override { return E_NOTIMPL; }
    STDMETHODIMP OnLowResource(DWORD) override { return S_OK; }
    STDMETHODIMP OnProgress(ULONG, ULONG, ULONG, LPCWSTR) override { return S_OK; }
    STDMETHODIMP OnStopBinding(HRESULT Status, LPCWSTR) override
    {
        assert(!m_Done);
        m_Status = Status;
        m_Done = true;
        return S_OK;
    }
    STDMETHODIMP GetBindInfo(DWORD *Flags, BINDINFO *Info) override
    {
        ULONG Size;

        if (!Flags || !Info)
            return E_INVALIDARG;
        *Flags = BINDF_ASYNCHRONOUS | BINDF_ASYNCSTORAGE | BINDF_PULLDATA | BINDF_GETNEWESTVERSION | BINDF_NOWRITECACHE;
        Size = Info->cbSize;
        ZeroMemory(Info, Size);
        Info->cbSize = Size;
        Info->dwOptions = BINDINFO_OPTIONS_USE_IE_ENCODING;
        if (m_Method == "GET")
            Info->dwBindVerb = BINDVERB_GET;
        else if (m_Method == "POST")
            Info->dwBindVerb = BINDVERB_POST;
        else if (m_Method == "PUT")
            Info->dwBindVerb = BINDVERB_PUT;
        else
        {
            std::wstring Verb = Utf8ToWide(m_Method);
            Info->dwBindVerb = BINDVERB_CUSTOM;
            Info->szCustomVerb = (LPWSTR)CoTaskMemAlloc((Verb.size() + 1) * sizeof(WCHAR));
            if (!Info->szCustomVerb)
                return E_OUTOFMEMORY;
            CopyMemory(Info->szCustomVerb, Verb.c_str(), (Verb.size() + 1) * sizeof(WCHAR));
        }
        if (m_HasBody && m_Method != "GET")
        {
            IStream *Body = nullptr;
            LARGE_INTEGER Start = {};
            HRESULT Status = CreateStreamOnHGlobal(nullptr, TRUE, &Body);

            if (FAILED(Status))
                return Status;
            Status = Body->Write(m_Body.data(), (ULONG)m_Body.size(), nullptr);
            if (SUCCEEDED(Status))
                Status = Body->Seek(Start, STREAM_SEEK_SET, nullptr);
            if (FAILED(Status))
            {
                Body->Release();
                return Status;
            }
            Info->stgmedData.tymed = TYMED_ISTREAM;
            Info->stgmedData.pstm = Body;
            Info->cbstgmedData = (DWORD)m_Body.size();
        }
        return S_OK;
    }
    STDMETHODIMP OnDataAvailable(DWORD, DWORD, FORMATETC *, STGMEDIUM *Medium) override
    {
        char Buffer[16384];
        ULONG Read;
        HRESULT hr;

        if (!Medium || Medium->tymed != TYMED_ISTREAM || !Medium->pstm)
            return S_OK;
        do
        {
            Read = 0;
            hr = Medium->pstm->Read(Buffer, sizeof(Buffer), &Read);
            m_Content.append(Buffer, Read);
        } while (hr == S_OK && Read);
        return S_OK;
    }
    STDMETHODIMP OnObjectAvailable(REFIID, IUnknown *) override { return S_OK; }
    STDMETHODIMP BeginningTransaction(LPCWSTR, LPCWSTR, DWORD, LPWSTR *Additional) override
    {
        std::wstring Header;

        if (!Additional)
            return E_INVALIDARG;
        *Additional = nullptr;
        if (m_Headers.empty())
            return S_OK;
        Header = Utf8ToWide(m_Headers) + L"\r\n";
        *Additional = (LPWSTR)CoTaskMemAlloc((Header.size() + 1) * sizeof(WCHAR));
        if (!*Additional)
            return E_OUTOFMEMORY;
        CopyMemory(*Additional, Header.c_str(), (Header.size() + 1) * sizeof(WCHAR));
        return S_OK;
    }
    STDMETHODIMP OnResponse(DWORD Code, LPCWSTR Headers, LPCWSTR, LPWSTR *Additional) override
    {
        if (Additional)
            *Additional = nullptr;
        m_Code = Code;
        m_ResponseHeaders = Headers ? WideToUtf8(Headers) : std::string();
        return S_OK;
    }

    bool m_Done = false;
    HRESULT m_Status = E_FAIL;
    DWORD m_Code = 0;
    std::string m_ResponseHeaders;
    std::string m_Content;

private:
    ~RequestCallback() = default;

    LONG m_Refs = 1;
    std::string m_Method;
    std::string m_Headers;
    bool m_HasBody;
    std::string m_Body;
};

static BOOL CALLBACK
RequestUrl(PVOID, PCSTR Method, PCSTR Url, PCSTR Headers, PCSTR Body, SIZE_T BodyLength, ULONG *Status,
           PSTR *ResponseHeaders, PSTR *Data, SIZE_T *Length)
{
    RequestCallback *Callback;
    IMoniker *Moniker = nullptr;
    IBindCtx *Context = nullptr;
    IStream *Stream = nullptr;
    HRESULT hr;
    MSG Message;
    BOOL Done = FALSE;

    assert(Method && Url && Status && ResponseHeaders && Data && Length);
    *Status = 0;
    *ResponseHeaders = *Data = nullptr;
    *Length = 0;
    Callback = new (std::nothrow) RequestCallback(Method, Headers, Body, BodyLength);
    if (!Callback)
        return FALSE;
    hr = CreateURLMonikerEx(nullptr, Utf8ToWide(Url).c_str(), &Moniker, URL_MK_UNIFORM);
    if (SUCCEEDED(hr))
        hr = CreateAsyncBindCtx(0, Callback, nullptr, &Context);
    if (SUCCEEDED(hr))
        hr = Moniker->BindToStorage(Context, nullptr, IID_IStream, (void **)&Stream);
    NotifyRequestStarted();
    if (SUCCEEDED(hr))
    {
        while (!Callback->m_Done)
        {
            if (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
            else
                MsgWaitForMultipleObjects(0, nullptr, FALSE, INFINITE, QS_ALLINPUT);
        }
        hr = Callback->m_Status;
    }
    if (Stream)
        Stream->Release();
    if (Context)
    {
        RevokeBindStatusCallback(Context, Callback);
        Context->Release();
    }
    if (Moniker)
        Moniker->Release();
    if (SUCCEEDED(hr) || Callback->m_Code)
    {
        *Status = Callback->m_Code ? Callback->m_Code : 200;
        *ResponseHeaders = HeapCopy(Callback->m_ResponseHeaders);
        *Data = HeapCopy(Callback->m_Content);
        *Length = Callback->m_Content.size();
        Done = *ResponseHeaders && *Data;
        if (!Done)
        {
            FreeData(nullptr, *ResponseHeaders);
            FreeData(nullptr, *Data);
            *ResponseHeaders = *Data = nullptr;
            *Length = 0;
        }
    }
    Callback->Release();
    return Done;
}

static std::string
ReadStream(IStream *Stream)
{
    std::string Content;
    char Buffer[16384];
    ULONG Read;
    HRESULT hr;

    for (;;)
    {
        Read = 0;
        hr = Stream->Read(Buffer, sizeof(Buffer), &Read);
        if (FAILED(hr))
            break;
        assert(Read <= sizeof(Buffer));
        Content.append(Buffer, Read);
        if (hr == S_FALSE || !Read)
            break;
    }
    return Content;
}

static std::string
DecodeText(const std::string &Data)
{
    if (Data.size() >= 3 && !memcmp(Data.data(), "\xEF\xBB\xBF", 3))
        return Data.substr(3);
    if (Data.size() >= 2 && !memcmp(Data.data(), "\xFF\xFE", 2))
        return WideToUtf8(std::wstring((const wchar_t *)(Data.data() + 2), (Data.size() - 2) / sizeof(wchar_t)));
    if (Data.size() >= 2 && !(Data.size() % sizeof(wchar_t)) && Data[0] && !Data[1])
        return WideToUtf8(std::wstring((const wchar_t *)Data.data(), Data.size() / sizeof(wchar_t)));
    return Data;
}

static std::string
EscapeHtml(const std::string &Text)
{
    std::string Result;

    for (char Character : Text)
    {
        switch (Character)
        {
            case '&': Result += "&amp;"; break;
            case '<': Result += "&lt;"; break;
            case '>': Result += "&gt;"; break;
            case '"': Result += "&quot;"; break;
            default: Result += Character;
        }
    }
    return Result;
}

static bool
ReadGlobal(IDataObject *Data, CLIPFORMAT Format, std::string &Bytes)
{
    FORMATETC Etc = { Format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM Medium = {};
    bool Read = false;

    if (!Format || FAILED(Data->GetData(&Etc, &Medium)))
        return false;
    if (Medium.tymed == TYMED_HGLOBAL && Medium.hGlobal)
    {
        const char *Source = (const char *)GlobalLock(Medium.hGlobal);
        if (Source)
        {
            Bytes.assign(Source, GlobalSize(Medium.hGlobal));
            GlobalUnlock(Medium.hGlobal);
            Read = true;
        }
    }
    ReleaseStgMedium(&Medium);
    return Read;
}

static std::string
WideBytes(const std::string &Bytes)
{
    size_t Length = 0, Count = Bytes.size() / sizeof(WCHAR);
    const WCHAR *Text = (const WCHAR *)Bytes.data();

    while (Length < Count && Text[Length])
        Length++;
    return WideToUtf8(std::wstring(Text, Length));
}

static std::string
AnsiBytes(const std::string &Bytes)
{
    size_t Length = strnlen(Bytes.data(), Bytes.size());
    int Count = MultiByteToWideChar(CP_ACP, 0, Bytes.data(), (int)Length, nullptr, 0);
    std::wstring Wide(Count > 0 ? Count : 0, L'\0');

    if (Count > 0)
        MultiByteToWideChar(CP_ACP, 0, Bytes.data(), (int)Length, &Wide[0], Count);
    return WideToUtf8(Wide);
}

static long
HtmlOffset(const std::string &Data, const char *Key)
{
    size_t At = Data.find(Key);

    if (At == std::string::npos)
        return -1;
    return strtol(Data.c_str() + At + strlen(Key), nullptr, 10);
}

static bool
HtmlFromClipboard(const std::string &Bytes, std::string &Html)
{
    std::string Data(Bytes.data(), strnlen(Bytes.data(), Bytes.size()));
    long Size = (long)Data.size();
    long Start = HtmlOffset(Data, "StartHTML:"), End = HtmlOffset(Data, "EndHTML:");
    long FragmentStart = HtmlOffset(Data, "StartFragment:"), FragmentEnd = HtmlOffset(Data, "EndFragment:");

    if (Start >= 0 && Start < Size && End > Start)
    {
        Html = Data.substr(Start, std::min(End, Size) - Start);
        return true;
    }
    if (FragmentStart >= 0 && FragmentStart < Size && FragmentEnd > FragmentStart)
    {
        Html = "<html><head></head><body>" + Data.substr(FragmentStart, std::min(FragmentEnd, Size) - FragmentStart) +
               "</body></html>";
        return true;
    }
    return false;
}

std::string
ClipboardHtml(const std::string &Fragment)
{
    static const char Header[] = "Version:0.9\r\nStartHTML:%010u\r\nEndHTML:%010u\r\nStartFragment:%010u\r\n"
                                 "EndFragment:%010u\r\n";
    std::string Before = "<html><body>\r\n<!--StartFragment-->", After = "<!--EndFragment-->\r\n</body></html>";
    char Text[160];
    int HeaderLength = snprintf(Text, sizeof(Text), Header, 0u, 0u, 0u, 0u);
    unsigned StartHtml = (unsigned)HeaderLength, StartFragment = StartHtml + (unsigned)Before.size();
    unsigned EndFragment = StartFragment + (unsigned)Fragment.size(), EndHtml = EndFragment + (unsigned)After.size();

    snprintf(Text, sizeof(Text), Header, StartHtml, EndHtml, StartFragment, EndFragment);
    return std::string(Text) + Before + Fragment + After;
}

static HRESULT
WriteTextFile(LPCWSTR Path, const std::string &Text)
{
    HANDLE File = CreateFileW(Path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD Written = 0;
    BOOL Done;

    if (File == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32(GetLastError());
    Done = WriteFile(File, Text.data(), (DWORD)Text.size(), &Written, nullptr);
    CloseHandle(File);
    if (!Done)
        return HRESULT_FROM_WIN32(GetLastError());
    return Written == Text.size() ? S_OK : STG_E_MEDIUMFULL;
}

static bool
FindMember(ITypeInfo *Info, DISPID Id, DWORD &Can, BSTR *Name, int Depth = 0)
{
    TYPEATTR *Attr = nullptr;
    bool Found = false;

    if (!Info || Depth > 8 || FAILED(Info->GetTypeAttr(&Attr)))
        return false;
    for (UINT Index = 0; Index < Attr->cFuncs; Index++)
    {
        FUNCDESC *Desc;

        if (FAILED(Info->GetFuncDesc(Index, &Desc)))
            continue;
        if (Desc->memid == Id && !(Desc->wFuncFlags & FUNCFLAG_FRESTRICTED))
        {
            Found = true;
            switch (Desc->invkind)
            {
                case INVOKE_FUNC: Can |= fdexPropCanCall; break;
                case INVOKE_PROPERTYGET: Can |= fdexPropCanGet; break;
                case INVOKE_PROPERTYPUT: Can |= fdexPropCanPut; break;
                case INVOKE_PROPERTYPUTREF: Can |= fdexPropCanPutRef; break;
            }
        }
        Info->ReleaseFuncDesc(Desc);
    }
    for (UINT Index = 0; Index < Attr->cVars; Index++)
    {
        VARDESC *Desc;

        if (FAILED(Info->GetVarDesc(Index, &Desc)))
            continue;
        if (Desc->memid == Id)
        {
            Found = true;
            Can |= fdexPropCanGet | ((Desc->wVarFlags & VARFLAG_FREADONLY) ? 0 : fdexPropCanPut);
        }
        Info->ReleaseVarDesc(Desc);
    }
    if (Found && Name && !*Name)
    {
        UINT Count = 0;

        if (FAILED(Info->GetNames(Id, Name, 1, &Count)) || !Count)
            *Name = nullptr;
    }
    for (UINT Index = 0; !Found && Index < Attr->cImplTypes; Index++)
    {
        HREFTYPE Reference;
        ITypeInfo *Base = nullptr;

        if (SUCCEEDED(Info->GetRefTypeOfImplType(Index, &Reference)) &&
            SUCCEEDED(Info->GetRefTypeInfo(Reference, &Base)) && Base)
        {
            Found = FindMember(Base, Id, Can, Name, Depth + 1);
            Base->Release();
        }
    }
    Info->ReleaseTypeAttr(Attr);
    return Found;
}

static bool
ScriptToString(ITypeInfo *Info, const FUNCDESC *Desc)
{
    BSTR Name = nullptr;
    bool Found;

    if (Desc->invkind != INVOKE_FUNC || FAILED(Info->GetDocumentation(Desc->memid, &Name, nullptr, nullptr, nullptr)))
        return false;
    Found = Name && !wcscmp(Name, L"toString");
    SysFreeString(Name);
    return Found;
}

static void
ListMembers(ITypeInfo *Info, std::vector<DISPID> &Ids, int Depth = 0)
{
    TYPEATTR *Attr = nullptr;

    if (!Info || Depth > 8 || FAILED(Info->GetTypeAttr(&Attr)))
        return;
    for (UINT Index = 0; Index < Attr->cImplTypes; Index++)
    {
        HREFTYPE Reference;
        ITypeInfo *Base = nullptr;

        if (SUCCEEDED(Info->GetRefTypeOfImplType(Index, &Reference)) &&
            SUCCEEDED(Info->GetRefTypeInfo(Reference, &Base)) && Base)
        {
            ListMembers(Base, Ids, Depth + 1);
            Base->Release();
        }
    }
    for (UINT Index = 0; Index < Attr->cFuncs; Index++)
    {
        FUNCDESC *Desc;

        if (FAILED(Info->GetFuncDesc(Index, &Desc)))
            continue;
        if (!(Desc->wFuncFlags & (FUNCFLAG_FRESTRICTED | FUNCFLAG_FHIDDEN)) && Desc->memid < LNTWEB_DISPID_BASE &&
            !ScriptToString(Info, Desc) && std::find(Ids.begin(), Ids.end(), Desc->memid) == Ids.end())
        {
            Ids.push_back(Desc->memid);
        }
        Info->ReleaseFuncDesc(Desc);
    }
    for (UINT Index = 0; Index < Attr->cVars; Index++)
    {
        VARDESC *Desc;

        if (FAILED(Info->GetVarDesc(Index, &Desc)))
            continue;
        if (!(Desc->wVarFlags & (VARFLAG_FRESTRICTED | VARFLAG_FHIDDEN)) && Desc->memid < LNTWEB_DISPID_BASE &&
            std::find(Ids.begin(), Ids.end(), Desc->memid) == Ids.end())
        {
            Ids.push_back(Desc->memid);
        }
        Info->ReleaseVarDesc(Desc);
    }
    Info->ReleaseTypeAttr(Attr);
}

static DWORD
MemberProperties(DWORD Can, DWORD Fetch)
{
    DWORD All = Can | fdexPropCannotConstruct | fdexPropCannotSourceEvents;

    if (!(Can & fdexPropCanGet))
        All |= fdexPropCannotGet;
    if (!(Can & fdexPropCanPut))
        All |= fdexPropCannotPut;
    if (!(Can & fdexPropCanPutRef))
        All |= fdexPropCannotPutRef;
    if (!(Can & fdexPropCanCall))
        All |= fdexPropCannotCall;
    return All & Fetch;
}

class Document;

static const std::vector<std::string> DocumentBridges = {
    "IHTMLDocument2", "IHTMLDocument3", "IHTMLDocument4", "IHTMLDocument5", "IHTMLDocument6", "IHTMLDocument7",
    "IHTMLDocument8", "IDocumentEvent", "IDocumentSelector", "IDocumentRange", "IEventTarget",
};

static const std::vector<std::string> LegacyDocumentBridges = {
    "IHTMLDocument2", "IHTMLDocument3", "IHTMLDocument4", "IHTMLDocument5", "IHTMLDocument6",
    "IHTMLDocument8", "IDocumentEvent", "IDocumentSelector", "IDocumentRange",
};

static const std::vector<std::string> DocumentNodeBridges = {
    "IHTMLDOMNode", "IHTMLDOMNode2", "IHTMLDOMNode3",
};

static const std::vector<std::string> WindowBridges = {
    "IHTMLWindow2", "IHTMLWindow3", "IHTMLWindow4", "IHTMLWindow5", "IHTMLWindow6", "IHTMLWindow7", "IEventTarget",
};

static bool
SameObject(IUnknown *First, IUnknown *Second)
{
    IUnknown *A = nullptr, *B = nullptr;
    bool Same;

    if (FAILED(First->QueryInterface(IID_IUnknown, (void **)&A)))
        return false;
    if (FAILED(Second->QueryInterface(IID_IUnknown, (void **)&B)))
    {
        A->Release();
        return false;
    }
    Same = A == B;
    A->Release();
    B->Release();
    return Same;
}

class BridgeSet
{
public:
    BridgeSet() = default;
    BridgeSet(const BridgeSet &) = delete;
    BridgeSet &operator=(const BridgeSet &) = delete;
    ~BridgeSet();

    IUnknown *Find(REFIID Iid, BridgeOwner *Owner, const std::vector<std::string> &Allowed);
    IUnknown *Find(const BridgeEntry *Entry, BridgeOwner *Owner);

private:
    SRWLOCK m_Lock = SRWLOCK_INIT;
    std::map<const BridgeEntry *, BridgeBase *> m_Items;
};

class TypedNames
{
public:
    HRESULT Lookup(const std::vector<std::string> &Interfaces, LPOLESTR *Names, UINT Count, DISPID *Ids);
    const BridgeEntry *Owner(DISPID Id);
    const BridgeEntry *Resolve(const std::vector<std::string> &Interfaces, DISPID Id);

private:
    SRWLOCK m_Lock = SRWLOCK_INIT;
    std::map<DISPID, const BridgeEntry *> m_Ids;
};

class ConnectionPoint;

class ScriptObject : public IDispatchEx, public IMarkupContainer, public IConnectionPointContainer, public BridgeOwner
{
public:
    ScriptObject(Document *Owner, double Handle, std::vector<std::string> &&Interfaces);
    virtual ~ScriptObject();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT Index, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                        UINT *ArgError) override;
    STDMETHODIMP GetDispID(BSTR Name, DWORD Flags, DISPID *Id) override;
    STDMETHODIMP InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                          IServiceProvider *Caller) override;
    STDMETHODIMP DeleteMemberByName(BSTR Name, DWORD Flags) override;
    STDMETHODIMP DeleteMemberByDispID(DISPID Id) override;
    STDMETHODIMP GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties) override;
    STDMETHODIMP GetMemberName(DISPID Id, BSTR *Name) override;
    STDMETHODIMP GetNextDispID(DWORD Flags, DISPID Id, DISPID *Next) override;
    STDMETHODIMP GetNameSpaceParent(IUnknown **Parent) override;
    STDMETHODIMP OwningDoc(IHTMLDocument2 **Document) override;
    STDMETHODIMP EnumConnectionPoints(IEnumConnectionPoints **Points) override;
    STDMETHODIMP FindConnectionPoint(REFIID Iid, IConnectionPoint **Point) override;

    HRESULT BridgeQueryInterface(REFIID Iid, void **Object) override { return QueryInterface(Iid, Object); }
    ULONG BridgeAddRef() override { return AddRef(); }
    ULONG BridgeRelease() override { return Release(); }
    HRESULT Bridge(const char *Interface, const char *Name, BridgeKind Kind, VARIANT *Args, UINT Count,
                   VARIANT *Result) override;
    bool FireSinks(const std::string &Type, IDispatch *Event);
    HRESULT BridgeNames(REFIID Iid, LPOLESTR *Names, UINT Count, DISPID *Ids) override;
    HRESULT BridgeDispatch(void *Object, REFIID Iid, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                           EXCEPINFO *Exception, UINT *ArgError) override;

    double Handle() const { return m_Handle; }
    bool Apply(const char *Function, ScriptValue &Value);
    bool TryAddRef();

private:
    std::string Target() const;
    bool DispName(std::string &Name);
    ITypeInfo *TypeInfo();
    HRESULT InvokeCaller(DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                         UINT *ArgError, IServiceProvider *Caller);

    LONG m_Refs = 1;
    Document *m_Owner;
    double m_Handle;
    std::vector<std::string> m_Interfaces;
    BridgeSet m_Bridges;
    TypedNames m_Typed;
    std::vector<DISPID> m_PluginIds;
    std::vector<DISPID> m_Builtins;
    bool m_Listed = false;
    ConnectionPoint *m_EventsPoint = nullptr;
    ConnectionPoint *m_Events2Point = nullptr;
    SRWLOCK m_DispNameLock = SRWLOCK_INIT;
    bool m_HaveDispName = false;
    std::string m_DispName;
};

class ScriptEnum : public IEnumVARIANT
{
public:
    ScriptEnum(Document *Owner, double Handle, ULONG Index);
    virtual ~ScriptEnum();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Next(ULONG Count, VARIANT *Items, ULONG *Fetched) override;
    STDMETHODIMP Skip(ULONG Count) override;
    STDMETHODIMP Reset() override;
    STDMETHODIMP Clone(IEnumVARIANT **Copy) override;

private:
    ULONG Length();

    LONG m_Refs = 1;
    Document *m_Owner;
    double m_Handle;
    ULONG m_Index;
};

class ConnectionPoint final : public IConnectionPoint
{
public:
    ConnectionPoint(IUnknown *Owner, REFIID Iid) : m_Owner(Owner), m_Iid(Iid) {}
    ~ConnectionPoint();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetConnectionInterface(IID *Iid) override;
    STDMETHODIMP GetConnectionPointContainer(IConnectionPointContainer **Container) override;
    STDMETHODIMP Advise(IUnknown *Sink, DWORD *Cookie) override;
    STDMETHODIMP Unadvise(DWORD Cookie) override;
    STDMETHODIMP EnumConnections(IEnumConnections **Connections) override;

    const IID &Iid() const { return m_Iid; }
    std::vector<IUnknown *> Sinks() const;
    bool Fire(DISPID Id, IDispatch *Argument);
    bool FireParams(DISPID Id, DISPPARAMS *Params);

private:
    IUnknown *m_Owner;
    IID m_Iid;
    std::vector<IUnknown *> m_Sinks;
};

class EnumConnections : public IEnumConnections
{
public:
    explicit EnumConnections(const std::vector<CONNECTDATA> &Items, size_t Position = 0);
    virtual ~EnumConnections();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Next(ULONG Count, CONNECTDATA *Items, ULONG *Fetched) override;
    STDMETHODIMP Skip(ULONG Count) override;
    STDMETHODIMP Reset() override;
    STDMETHODIMP Clone(IEnumConnections **Clone) override;

private:
    LONG m_Refs = 1;
    std::vector<CONNECTDATA> m_Items;
    size_t m_Position;
};

class EventObject : public BridgeImplIHTMLEventObj, public BridgeOwner
{
public:
    explicit EventObject(const char *Type) : BridgeImplIHTMLEventObj(this), m_Type(Type) {}
    virtual ~EventObject() = default;

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *,
                        UINT *) override;

    STDMETHODIMP get_srcElement(IHTMLElement **p) override;
    STDMETHODIMP get_altKey(VARIANT_BOOL *p) override { return GetFalse(p); }
    STDMETHODIMP get_ctrlKey(VARIANT_BOOL *p) override { return GetFalse(p); }
    STDMETHODIMP get_shiftKey(VARIANT_BOOL *p) override { return GetFalse(p); }
    STDMETHODIMP put_returnValue(VARIANT v) override;
    STDMETHODIMP get_returnValue(VARIANT *p) override;
    STDMETHODIMP put_cancelBubble(VARIANT_BOOL v) override;
    STDMETHODIMP get_cancelBubble(VARIANT_BOOL *p) override;
    STDMETHODIMP get_fromElement(IHTMLElement **p) override { return get_srcElement(p); }
    STDMETHODIMP get_toElement(IHTMLElement **p) override { return get_srcElement(p); }
    STDMETHODIMP get_keyCode(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_button(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_type(BSTR *p) override;
    STDMETHODIMP get_reason(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_x(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_y(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_clientX(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_clientY(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_offsetX(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_offsetY(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_screenX(LONG *p) override { return GetZero(p); }
    STDMETHODIMP get_screenY(LONG *p) override { return GetZero(p); }

    HRESULT BridgeQueryInterface(REFIID Iid, void **Object) override { return QueryInterface(Iid, Object); }
    ULONG BridgeAddRef() override { return AddRef(); }
    ULONG BridgeRelease() override { return Release(); }
    HRESULT Bridge(const char *Interface, const char *Name, BridgeKind, VARIANT *, UINT, VARIANT *) override
    {
        return BridgeUnsupported(Interface, Name);
    }

    bool Cancelled() const;

private:
    static HRESULT GetFalse(VARIANT_BOOL *p);
    static HRESULT GetZero(LONG *p);

    LONG m_Refs = 1;
    std::string m_Type;
    VARIANT m_ReturnValue = { { { VT_EMPTY } } };
    bool m_CancelBubble = false;
};

class NavigateCallback : public IBindStatusCallback, public IHttpNegotiate
{
public:
    NavigateCallback(std::string &&Body, std::string &&ContentType) : m_Body(std::move(Body)), m_ContentType(std::move(ContentType)) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IBindStatusCallback))
            *Object = static_cast<IBindStatusCallback *>(this);
        else if (IsEqualIID(Iid, IID_IHttpNegotiate))
            *Object = static_cast<IHttpNegotiate *>(this);
        else
        {
            *Object = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
            delete this;
        return Refs;
    }
    STDMETHODIMP OnStartBinding(DWORD, IBinding *) override { return S_OK; }
    STDMETHODIMP GetPriority(LONG *Priority) override
    {
        if (!Priority)
            return E_INVALIDARG;
        *Priority = THREAD_PRIORITY_NORMAL;
        return S_OK;
    }
    STDMETHODIMP OnLowResource(DWORD) override { return S_OK; }
    STDMETHODIMP OnProgress(ULONG, ULONG, ULONG, LPCWSTR) override { return S_OK; }
    STDMETHODIMP OnStopBinding(HRESULT, LPCWSTR) override { return S_OK; }
    STDMETHODIMP GetBindInfo(DWORD *Flags, BINDINFO *Info) override;
    STDMETHODIMP OnDataAvailable(DWORD, DWORD, FORMATETC *, STGMEDIUM *) override { return S_OK; }
    STDMETHODIMP OnObjectAvailable(REFIID, IUnknown *) override { return S_OK; }
    STDMETHODIMP BeginningTransaction(LPCWSTR, LPCWSTR, DWORD, LPWSTR *Additional) override;
    STDMETHODIMP OnResponse(DWORD, LPCWSTR, LPCWSTR, LPWSTR *Additional) override
    {
        if (Additional)
            *Additional = nullptr;
        return S_OK;
    }

private:
    virtual ~NavigateCallback() = default;

    LONG m_Refs = 1;
    std::string m_Body;
    std::string m_ContentType;
};

class EnumConnectionPoints : public IEnumConnectionPoints
{
public:
    explicit EnumConnectionPoints(const std::vector<IConnectionPoint *> &Items, size_t Position = 0);
    virtual ~EnumConnectionPoints();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Next(ULONG Count, IConnectionPoint **Items, ULONG *Fetched) override;
    STDMETHODIMP Skip(ULONG Count) override;
    STDMETHODIMP Reset() override;
    STDMETHODIMP Clone(IEnumConnectionPoints **Clone) override;

private:
    LONG m_Refs = 1;
    std::vector<IConnectionPoint *> m_Items;
    size_t m_Position;
};

class Window;

class WindowDispatchEx : public IDispatchEx
{
public:
    explicit WindowDispatchEx(Window *Owner) : m_Owner(Owner) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT Index, LCID Lcid, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID Iid, LPOLESTR *Names, UINT Count, LCID Lcid, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                        EXCEPINFO *Exception, UINT *ArgError) override;
    STDMETHODIMP GetDispID(BSTR Name, DWORD Flags, DISPID *Id) override;
    STDMETHODIMP InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                          EXCEPINFO *Exception, IServiceProvider *Caller) override;
    STDMETHODIMP DeleteMemberByName(BSTR Name, DWORD Flags) override;
    STDMETHODIMP DeleteMemberByDispID(DISPID Id) override;
    STDMETHODIMP GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties) override;
    STDMETHODIMP GetMemberName(DISPID Id, BSTR *Name) override;
    STDMETHODIMP GetNextDispID(DWORD Flags, DISPID Id, DISPID *Next) override;
    STDMETHODIMP GetNameSpaceParent(IUnknown **Parent) override;

private:
    struct ForeignName
    {
        std::wstring Name;
        ULONG Engine;
        DISPID Id;
    };

    Window *m_Owner;
    std::vector<DISPID> m_Builtins;
    std::vector<ForeignName> m_Foreign;
    bool m_Listed = false;
};

class WindowServices : public IServiceProvider
{
public:
    explicit WindowServices(Window *Owner) : m_Owner(Owner) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP QueryService(REFGUID Service, REFIID Iid, void **Object) override;

private:
    Window *m_Owner;
};

class ScriptSite final : public IActiveScriptSite, public IOleCommandTarget
{
public:
    explicit ScriptSite(Window *Owner) : m_Owner(Owner) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP GetLCID(LCID *Lcid) override;
    STDMETHODIMP GetItemInfo(LPCOLESTR Name, DWORD Mask, IUnknown **Item, ITypeInfo **Info) override;
    STDMETHODIMP GetDocVersionString(BSTR *Version) override;
    STDMETHODIMP OnScriptTerminate(const VARIANT *Result, const EXCEPINFO *Exception) override;
    STDMETHODIMP OnStateChange(SCRIPTSTATE State) override;
    STDMETHODIMP OnScriptError(IActiveScriptError *Error) override;
    STDMETHODIMP OnEnterScript() override { return S_OK; }
    STDMETHODIMP OnLeaveScript() override { return S_OK; }

    STDMETHODIMP QueryStatus(const GUID *Group, ULONG Count, OLECMD *Commands, OLECMDTEXT *Text) override;
    STDMETHODIMP Exec(const GUID *Group, DWORD Id, DWORD Option, VARIANT *In, VARIANT *Out) override;

    void Detach() { m_Owner = nullptr; }

private:
    LONG m_Refs = 1;
    Window *m_Owner;
};

static HRESULT CurrentLocation(BridgeImplIHTMLWindow2 *Source, IHTMLLocation **Current);
static HRESULT DetachedLocation(BridgeImplIHTMLWindow2 *Source, bool Protocol, BSTR *Value);

class LocationProxy final : public IHTMLLocation, public IDispatchEx
{
public:
    explicit LocationProxy(BridgeImplIHTMLWindow2 *Source) : m_Source(Source) {}

    void Detach() { m_Source = nullptr; }

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IHTMLLocation) ||
            IsEqualIID(Iid, DIID_DispHTMLLocation))
            *Object = static_cast<IHTMLLocation *>(this);
        else if (IsEqualIID(Iid, IID_IDispatchEx))
            *Object = static_cast<IDispatchEx *>(this);
        else
        {
            *Object = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override
    {
        LONG Refs = InterlockedIncrement(&m_Refs);

        if (Refs == 2 && m_Source)
            m_Source->AddRef();
        return Refs;
    }
    STDMETHODIMP_(ULONG) Release() override
    {
        BridgeImplIHTMLWindow2 *Source = m_Source;
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
            delete this;
        else if (Refs == 1 && Source)
            Source->Release();
        return Refs;
    }

#define LNTWEB_LOCATION_FORWARD(Call)                 \
    {                                                 \
        IHTMLLocation *Current = nullptr;             \
        HRESULT hr = Resolve(&Current);               \
        if (FAILED(hr))                               \
            return hr;                                \
        hr = Current->Call;                           \
        Current->Release();                           \
        return hr;                                    \
    }
#define LNTWEB_LOCATION_FORWARD_EX(Call)              \
    {                                                 \
        IDispatchEx *Current = nullptr;               \
        HRESULT hr = ResolveEx(&Current);             \
        if (FAILED(hr))                               \
            return hr;                                \
        hr = Current->Call;                           \
        Current->Release();                           \
        return hr;                                    \
    }

    STDMETHODIMP GetTypeInfoCount(UINT *Count) override LNTWEB_LOCATION_FORWARD(GetTypeInfoCount(Count))
    STDMETHODIMP GetTypeInfo(UINT Index, LCID Lcid, ITypeInfo **Info) override
        LNTWEB_LOCATION_FORWARD(GetTypeInfo(Index, Lcid, Info))
    STDMETHODIMP GetIDsOfNames(REFIID Iid, LPOLESTR *Names, UINT Count, LCID Lcid, DISPID *Ids) override
        LNTWEB_LOCATION_FORWARD(GetIDsOfNames(Iid, Names, Count, Lcid, Ids))
    STDMETHODIMP Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                        EXCEPINFO *Exception, UINT *ArgError) override
        LNTWEB_LOCATION_FORWARD(Invoke(Id, Iid, Lcid, Flags, Params, Result, Exception, ArgError))

    STDMETHODIMP put_href(BSTR v) override LNTWEB_LOCATION_FORWARD(put_href(v))
    STDMETHODIMP get_href(BSTR *p) override
    {
        HRESULT Detached = DetachedLocation(m_Source, false, p);
        if (Detached != S_FALSE)
            return Detached;
        LNTWEB_LOCATION_FORWARD(get_href(p))
    }
    STDMETHODIMP put_protocol(BSTR v) override LNTWEB_LOCATION_FORWARD(put_protocol(v))
    STDMETHODIMP get_protocol(BSTR *p) override
    {
        HRESULT Detached = DetachedLocation(m_Source, true, p);
        if (Detached != S_FALSE)
            return Detached;
        LNTWEB_LOCATION_FORWARD(get_protocol(p))
    }
    STDMETHODIMP put_host(BSTR v) override LNTWEB_LOCATION_FORWARD(put_host(v))
    STDMETHODIMP get_host(BSTR *p) override LNTWEB_LOCATION_FORWARD(get_host(p))
    STDMETHODIMP put_hostname(BSTR v) override LNTWEB_LOCATION_FORWARD(put_hostname(v))
    STDMETHODIMP get_hostname(BSTR *p) override LNTWEB_LOCATION_FORWARD(get_hostname(p))
    STDMETHODIMP put_port(BSTR v) override LNTWEB_LOCATION_FORWARD(put_port(v))
    STDMETHODIMP get_port(BSTR *p) override LNTWEB_LOCATION_FORWARD(get_port(p))
    STDMETHODIMP put_pathname(BSTR v) override LNTWEB_LOCATION_FORWARD(put_pathname(v))
    STDMETHODIMP get_pathname(BSTR *p) override LNTWEB_LOCATION_FORWARD(get_pathname(p))
    STDMETHODIMP put_search(BSTR v) override LNTWEB_LOCATION_FORWARD(put_search(v))
    STDMETHODIMP get_search(BSTR *p) override LNTWEB_LOCATION_FORWARD(get_search(p))
    STDMETHODIMP put_hash(BSTR v) override LNTWEB_LOCATION_FORWARD(put_hash(v))
    STDMETHODIMP get_hash(BSTR *p) override LNTWEB_LOCATION_FORWARD(get_hash(p))
    STDMETHODIMP reload(VARIANT_BOOL flag) override LNTWEB_LOCATION_FORWARD(reload(flag))
    STDMETHODIMP replace(BSTR bstr) override LNTWEB_LOCATION_FORWARD(replace(bstr))
    STDMETHODIMP assign(BSTR bstr) override LNTWEB_LOCATION_FORWARD(assign(bstr))
    STDMETHODIMP toString(BSTR *String) override
    {
        HRESULT Detached = DetachedLocation(m_Source, false, String);
        if (Detached != S_FALSE)
            return Detached;
        LNTWEB_LOCATION_FORWARD(toString(String))
    }

    STDMETHODIMP GetDispID(BSTR Name, DWORD Flags, DISPID *Id) override
        LNTWEB_LOCATION_FORWARD_EX(GetDispID(Name, Flags, Id))
    STDMETHODIMP InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                          IServiceProvider *Caller) override
        LNTWEB_LOCATION_FORWARD_EX(InvokeEx(Id, Lcid, Flags, Params, Result, Exception, Caller))
    STDMETHODIMP DeleteMemberByName(BSTR Name, DWORD Flags) override
        LNTWEB_LOCATION_FORWARD_EX(DeleteMemberByName(Name, Flags))
    STDMETHODIMP DeleteMemberByDispID(DISPID Id) override LNTWEB_LOCATION_FORWARD_EX(DeleteMemberByDispID(Id))
    STDMETHODIMP GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties) override
        LNTWEB_LOCATION_FORWARD_EX(GetMemberProperties(Id, Fetch, Properties))
    STDMETHODIMP GetMemberName(DISPID Id, BSTR *Name) override LNTWEB_LOCATION_FORWARD_EX(GetMemberName(Id, Name))
    STDMETHODIMP GetNextDispID(DWORD Flags, DISPID Id, DISPID *Next) override
        LNTWEB_LOCATION_FORWARD_EX(GetNextDispID(Flags, Id, Next))
    STDMETHODIMP GetNameSpaceParent(IUnknown **Parent) override LNTWEB_LOCATION_FORWARD_EX(GetNameSpaceParent(Parent))

#undef LNTWEB_LOCATION_FORWARD
#undef LNTWEB_LOCATION_FORWARD_EX

private:
    ~LocationProxy() = default;

    HRESULT Resolve(IHTMLLocation **Current)
    {
        HRESULT hr;

        *Current = nullptr;
        if (!m_Source)
            return E_ACCESSDENIED;
        hr = CurrentLocation(m_Source, Current);
        if (SUCCEEDED(hr) && !*Current)
            hr = E_FAIL;
        assert(FAILED(hr) || static_cast<IUnknown *>(*Current) != static_cast<IUnknown *>(static_cast<IHTMLLocation *>(this)));
        return hr;
    }
    HRESULT ResolveEx(IDispatchEx **Current)
    {
        IHTMLLocation *Location = nullptr;
        HRESULT hr = Resolve(&Location);

        *Current = nullptr;
        if (FAILED(hr))
            return hr;
        hr = Location->QueryInterface(IID_IDispatchEx, (void **)Current);
        Location->Release();
        return hr;
    }

    LONG m_Refs = 1;
    BridgeImplIHTMLWindow2 *m_Source;
};

class Window : public BridgeImplIHTMLWindow2, public IConnectionPointContainer, public IHTMLPrivateWindow, public BridgeOwner
{
public:
    explicit Window(Document *Owner);
    virtual ~Window();

    HRESULT QueryService(REFGUID Service, REFIID Iid, void **Object);

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                        UINT *ArgError) override;

    STDMETHODIMP get_document(IHTMLDocument2 **Value) override;
    STDMETHODIMP execScript(BSTR Code, BSTR Language, VARIANT *Result) override;
    STDMETHODIMP get_external(IDispatch **Value) override;
    STDMETHODIMP get_parent(IHTMLWindow2 **Value) override;
    STDMETHODIMP get_top(IHTMLWindow2 **Value) override;
    STDMETHODIMP get_location(IHTMLLocation **Value) override;
    STDMETHODIMP focus() override;

    STDMETHODIMP EnumConnectionPoints(IEnumConnectionPoints **Points) override;
    STDMETHODIMP FindConnectionPoint(REFIID Iid, IConnectionPoint **Point) override;

    STDMETHODIMP SuperNavigate(BSTR Url, BSTR, BSTR, BSTR, VARIANT *PostData, VARIANT *Headers, ULONG Flags) override;
    STDMETHODIMP GetPendingUrl(BSTR *) override
    {
        LNTWEB_TRACE_NOTIMPL();
        return E_NOTIMPL;
    }
    STDMETHODIMP SetPICSTarget(IOleCommandTarget *) override
    {
        LNTWEB_TRACE_NOTIMPL();
        return E_NOTIMPL;
    }
    STDMETHODIMP PICSComplete(int) override
    {
        LNTWEB_TRACE_NOTIMPL();
        return E_NOTIMPL;
    }
    STDMETHODIMP FindWindowByName(LPCWSTR, IHTMLWindow2 **) override
    {
        LNTWEB_TRACE_NOTIMPL();
        return E_NOTIMPL;
    }
    STDMETHODIMP GetAddressBarUrl(BSTR *Url) override;

    HRESULT BridgeQueryInterface(REFIID Iid, void **Object) override { return QueryInterface(Iid, Object); }
    ULONG BridgeAddRef() override { return AddRef(); }
    ULONG BridgeRelease() override { return Release(); }
    HRESULT Bridge(const char *Interface, const char *Name, BridgeKind Kind, VARIANT *Args, UINT Count,
                   VARIANT *Result) override;
    HRESULT BridgeNames(REFIID, LPOLESTR *Names, UINT Count, DISPID *Ids) override
    {
        return GetIDsOfNames(IID_NULL, Names, Count, 0, Ids);
    }
    HRESULT BridgeDispatch(void *Object, REFIID Iid, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                           EXCEPINFO *Exception, UINT *ArgError) override
    {
        const BridgeEntry *Entry = m_Typed.Owner(Id);
        HRESULT hr;

        if (Entry && !IsEqualIID(*Entry->Iid, Iid))
            return Invoke(Id, IID_NULL, 0, Flags, Params, Result, Exception, ArgError);
        hr = BridgeInvoke(Object, Iid, Id, Flags, Params, Result, Exception, ArgError);
        if (hr == DISP_E_MEMBERNOTFOUND && !Entry)
            hr = Invoke(Id, IID_NULL, 0, Flags, Params, Result, Exception, ArgError);
        return hr;
    }

    void FireLoad();
    void FireError(const std::string &Message, const std::wstring &Url, int Line);
    void Detach(const std::string &Url)
    {
        m_DetachedUrl = Url;
        m_Owner = nullptr;
    }
    Document *Owner() const { return m_Owner; }
    const std::string &DetachedUrl() const { return m_DetachedUrl; }
    HRESULT QueryScriptSite(REFIID Iid, void **Object);
    void ResetScriptSite();
    HRESULT InvokeCaller(DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                         UINT *ArgError, IServiceProvider *Caller);
    HRESULT PostMessageCaller(DISPPARAMS *Params, VARIANT *Result, IServiceProvider *Caller);

private:
    LONG m_Refs = 1;
    Document *m_Owner;
    ScriptSite *m_ScriptSite = nullptr;
    BridgeSet m_Bridges;
    TypedNames m_Typed;
    ConnectionPoint m_EventsPoint{ static_cast<IHTMLWindow2 *>(this), DIID_HTMLWindowEvents };
    ConnectionPoint m_Events2Point{ static_cast<IHTMLWindow2 *>(this), DIID_HTMLWindowEvents2 };
    WindowDispatchEx m_DispatchEx{ this };
    WindowServices m_Services{ this };
    IHTMLDocument2 *m_Detached = nullptr;
    LocationProxy *m_Location = nullptr;
    std::string m_DetachedUrl;
};

class DocumentNode;

class NodeServices : public IServiceProvider
{
public:
    explicit NodeServices(DocumentNode *Owner) : m_Owner(Owner) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP QueryService(REFGUID Service, REFIID Iid, void **Object) override;

private:
    DocumentNode *m_Owner;
};

class DocumentNode : public DelegateImplIHTMLDocument2, public DelegateImplIHTMLDocument3, public DelegateOwner
{
public:
    explicit DocumentNode(Document *Owner);
    DocumentNode();
    virtual ~DocumentNode();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                        EXCEPINFO *Exception, UINT *ArgError) override;
    STDMETHODIMP get_readyState(BSTR *Value) override;
    STDMETHODIMP get_parentWindow(IHTMLWindow2 **Value) override;

    HRESULT DelegateQueryInterface(REFIID Iid, void **Object) override { return QueryInterface(Iid, Object); }
    ULONG DelegateAddRef() override { return AddRef(); }
    ULONG DelegateRelease() override { return Release(); }
    HRESULT DelegateTarget(REFIID Iid, void **Object) override;

    HRESULT QueryService(REFGUID Service, REFIID Iid, void **Object);
    void Detach();

private:
    LONG m_Refs = 1;
    Document *m_Owner;
    IHTMLWindow2 *m_Window = nullptr;
    NodeServices m_Services{ this };
    SRWLOCK m_Lock = SRWLOCK_INIT;
    std::map<const IID *, BridgeBase *> m_Delegates;
};

class ViewObject : public IViewObjectEx
{
public:
    explicit ViewObject(Document *Owner) : m_Owner(Owner) {}
    ~ViewObject();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Draw(DWORD Aspect, LONG, void *, DVTARGETDEVICE *, HDC, HDC Dc, LPCRECTL Bounds, LPCRECTL,
                      BOOL(STDMETHODCALLTYPE *)(ULONG_PTR), ULONG_PTR) override;
    STDMETHODIMP GetColorSet(DWORD, LONG, void *, DVTARGETDEVICE *, HDC, LOGPALETTE **ColorSet) override;
    STDMETHODIMP Freeze(DWORD Aspect, LONG, void *, DWORD *Key) override;
    STDMETHODIMP Unfreeze(DWORD Key) override;
    STDMETHODIMP SetAdvise(DWORD Aspects, DWORD Flags, IAdviseSink *Sink) override;
    STDMETHODIMP GetAdvise(DWORD *Aspects, DWORD *Flags, IAdviseSink **Sink) override;
    STDMETHODIMP GetExtent(DWORD Aspect, LONG, DVTARGETDEVICE *, LPSIZEL Size) override;
    STDMETHODIMP GetRect(DWORD Aspect, LPRECTL Rect) override;
    STDMETHODIMP GetViewStatus(DWORD *Status) override;
    STDMETHODIMP QueryHitPoint(DWORD Aspect, LPCRECT Bounds, POINT Location, LONG, DWORD *Result) override;
    STDMETHODIMP QueryHitRect(DWORD Aspect, LPCRECT Bounds, LPCRECT Location, LONG, DWORD *Result) override;
    STDMETHODIMP GetNaturalExtent(DWORD Aspect, LONG, DVTARGETDEVICE *, HDC, DVEXTENTINFO *Info, LPSIZEL Size) override;

    bool DrawFrozen(HDC Dc, const RECT &Bounds);
    void ViewChanged()
    {
        if (m_Sink)
            m_Sink->OnViewChange(DVASPECT_CONTENT, -1);
    }

private:
    Document *m_Owner;
    IAdviseSink *m_Sink = nullptr;
    DWORD m_Aspects = 0;
    DWORD m_Flags = 0;
    DWORD m_FrozenKey = 0;
    DWORD m_LastKey = 0;
    HBITMAP m_Frozen = nullptr;
    SIZE m_FrozenSize = {};
};

class ObjectWithSite : public IObjectWithSite
{
public:
    explicit ObjectWithSite(Document *Owner) : m_Owner(Owner) {}
    ~ObjectWithSite();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP SetSite(IUnknown *Site) override;
    STDMETHODIMP GetSite(REFIID Iid, void **Site) override;

private:
    Document *m_Owner;
    IUnknown *m_Site = nullptr;
};

class ScriptCallback : public IDispatch
{
public:
    ScriptCallback(Document *Owner, double Reference);
    virtual ~ScriptCallback();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override
    {
        if (Info)
            *Info = nullptr;
        return DISP_E_BADINDEX;
    }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *,
                        UINT *) override;

    double Reference() const { return m_Reference; }

private:
    LONG m_Refs = 1;
    Document *m_Owner;
    double m_Reference;
};

template <class Interface>
class TearOff : public Interface
{
public:
    explicit TearOff(Document *Owner) : m_Owner(Owner) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

protected:
    Document *m_Owner;
};

class OleControl : public TearOff<IOleControl>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetControlInfo(CONTROLINFO *Info) override;
    STDMETHODIMP OnMnemonic(MSG *Message) override;
    STDMETHODIMP OnAmbientPropertyChange(DISPID Id) override;
    STDMETHODIMP FreezeEvents(BOOL Freeze) override;
};

class CommandTarget : public TearOff<IOleCommandTarget>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP QueryStatus(const GUID *Group, ULONG Count, OLECMD *Commands, OLECMDTEXT *Text) override;
    STDMETHODIMP Exec(const GUID *Group, DWORD Id, DWORD Option, VARIANT *In, VARIANT *Out) override;

private:
    DWORD MshtmlFlags(ULONG Id);
    HRESULT EditCommand(ULONG Id, VARIANT *In, VARIANT *Out);
};

class MarkupServices : public TearOff<IMarkupServices>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP CreateMarkupPointer(IMarkupPointer **Pointer) override;
    STDMETHODIMP CreateMarkupContainer(IMarkupContainer **Container) override;
    STDMETHODIMP CreateElement(ELEMENT_TAG_ID Tag, OLECHAR *Attributes, IHTMLElement **Element) override;
    STDMETHODIMP CloneElement(IHTMLElement *Element, IHTMLElement **Clone) override;
    STDMETHODIMP InsertElement(IHTMLElement *Element, IMarkupPointer *Start, IMarkupPointer *Finish) override;
    STDMETHODIMP RemoveElement(IHTMLElement *Element) override;
    STDMETHODIMP Remove(IMarkupPointer *Start, IMarkupPointer *Finish) override;
    STDMETHODIMP Copy(IMarkupPointer *Start, IMarkupPointer *Finish, IMarkupPointer *Target) override;
    STDMETHODIMP Move(IMarkupPointer *Start, IMarkupPointer *Finish, IMarkupPointer *Target) override;
    STDMETHODIMP InsertText(OLECHAR *Text, LONG Length, IMarkupPointer *Target) override;
    STDMETHODIMP ParseString(OLECHAR *Html, DWORD Flags, IMarkupContainer **Container, IMarkupPointer *Start,
                             IMarkupPointer *Finish) override;
    STDMETHODIMP ParseGlobal(HGLOBAL Html, DWORD Flags, IMarkupContainer **Container, IMarkupPointer *Start,
                             IMarkupPointer *Finish) override;
    STDMETHODIMP IsScopedElement(IHTMLElement *Element, BOOL *Scoped) override;
    STDMETHODIMP GetElementTagId(IHTMLElement *Element, ELEMENT_TAG_ID *Tag) override;
    STDMETHODIMP GetTagIDForName(BSTR Name, ELEMENT_TAG_ID *Tag) override;
    STDMETHODIMP GetNameForTagID(ELEMENT_TAG_ID Tag, BSTR *Name) override;
    STDMETHODIMP MovePointersToRange(IHTMLTxtRange *Range, IMarkupPointer *Start, IMarkupPointer *Finish) override;
    STDMETHODIMP MoveRangeToPointers(IMarkupPointer *Start, IMarkupPointer *Finish, IHTMLTxtRange *Range) override;
    STDMETHODIMP BeginUndoUnit(OLECHAR *Title) override;
    STDMETHODIMP EndUndoUnit() override;

private:
    HRESULT Container(const char *Name, VARIANT *Args, UINT Count, IMarkupContainer **Result);
    HRESULT Unsupported(const char *Name);
};

class WindowForBindingUI : public TearOff<IWindowForBindingUI>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP GetWindow(REFGUID Reason, HWND *Window) override;
};

class ServiceProvider : public TearOff<IServiceProvider>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP QueryService(REFGUID Service, REFIID Iid, void **Object) override;
};

class CustomDoc : public TearOff<ICustomDoc>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP SetUIHandler(IDocHostUIHandler *Handler) override;
};

class ObjectSafety : public TearOff<IObjectSafety>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetInterfaceSafetyOptions(REFIID Iid, DWORD *Supported, DWORD *Enabled) override;
    STDMETHODIMP SetInterfaceSafetyOptions(REFIID Iid, DWORD Mask, DWORD Enabled) override;

private:
    DWORD m_Enabled = 0;
};

class OleContainer : public TearOff<IOleContainer>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP ParseDisplayName(IBindCtx *, LPOLESTR, ULONG *, IMoniker **) override
    {
        LNTWEB_TRACE_NOTIMPL();
        return E_NOTIMPL;
    }
    STDMETHODIMP EnumObjects(DWORD Flags, IEnumUnknown **Objects) override;
    STDMETHODIMP LockContainer(BOOL Lock) override;

private:
    LONG m_Locks = 0;
};

class EnumUnknown : public IEnumUnknown
{
public:
    explicit EnumUnknown(const std::vector<IUnknown *> &Items, size_t Position = 0);
    virtual ~EnumUnknown();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Next(ULONG Count, IUnknown **Items, ULONG *Fetched) override;
    STDMETHODIMP Skip(ULONG Count) override;
    STDMETHODIMP Reset() override;
    STDMETHODIMP Clone(IEnumUnknown **Clone) override;

private:
    LONG m_Refs = 1;
    std::vector<IUnknown *> m_Items;
    size_t m_Position;
};

class TargetContainer : public TearOff<ITargetContainer>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetFrameUrl(LPWSTR *) override
    {
        LNTWEB_TRACE_NOTIMPL();
        return E_NOTIMPL;
    }
    STDMETHODIMP GetFramesContainer(IOleContainer **Container) override;
};

class SupportErrorInfo : public TearOff<ISupportErrorInfo>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP InterfaceSupportsErrorInfo(REFIID) override { return S_FALSE; }
};

class ClassInfo : public TearOff<IProvideMultipleClassInfo>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetClassInfo(ITypeInfo **Info) override;
    STDMETHODIMP GetGUID(DWORD Kind, GUID *Guid) override;
    STDMETHODIMP GetMultiTypeInfoCount(ULONG *Count) override;
    STDMETHODIMP GetInfoOfIndex(ULONG Index, DWORD Flags, ITypeInfo **CoClass, DWORD *TypeFlags, ULONG *Reserved,
                                IID *Primary, IID *Source) override;
};

class PersistFile : public TearOff<IPersistFile>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetClassID(CLSID *Clsid) override;
    STDMETHODIMP IsDirty() override { return S_FALSE; }
    STDMETHODIMP Load(LPCOLESTR Name, DWORD Mode) override;
    STDMETHODIMP Save(LPCOLESTR Name, BOOL Remember) override;
    STDMETHODIMP SaveCompleted(LPCOLESTR) override { return S_OK; }
    STDMETHODIMP GetCurFile(LPOLESTR *Name) override;

private:
    std::wstring m_File;
};

class PersistHistory : public TearOff<IPersistHistory>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetClassID(CLSID *Clsid) override;
    STDMETHODIMP LoadHistory(IStream *Stream, IBindCtx *) override;
    STDMETHODIMP SaveHistory(IStream *Stream) override;
    STDMETHODIMP SetPositionCookie(DWORD Cookie) override;
    STDMETHODIMP GetPositionCookie(DWORD *Cookie) override;
};

class MonikerProp : public TearOff<IMonikerProp>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP PutProperty(MONIKERPROPERTY Property, LPCWSTR Value) override;

private:
    std::wstring m_Mime;
};

class HlinkTarget : public TearOff<IHlinkTarget>
{
public:
    using TearOff::TearOff;
    ~HlinkTarget();

    STDMETHODIMP SetBrowseContext(IHlinkBrowseContext *Context) override;
    STDMETHODIMP GetBrowseContext(IHlinkBrowseContext **Context) override;
    STDMETHODIMP Navigate(DWORD Flags, LPCWSTR Location) override;
    STDMETHODIMP GetMoniker(LPCWSTR Location, DWORD Assign, IMoniker **Moniker) override;
    STDMETHODIMP GetFriendlyName(LPCWSTR Location, LPWSTR *Name) override;

private:
    IHlinkBrowseContext *m_Context = nullptr;
};

class DispatchEx : public TearOff<IDispatchEx>
{
public:
    using TearOff::TearOff;

    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT Index, LCID Lcid, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID Iid, LPOLESTR *Names, UINT Count, LCID Lcid, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                        EXCEPINFO *Exception, UINT *ArgError) override;
    STDMETHODIMP GetDispID(BSTR Name, DWORD Flags, DISPID *Id) override;
    STDMETHODIMP InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                          EXCEPINFO *Exception, IServiceProvider *Caller) override;
    STDMETHODIMP DeleteMemberByName(BSTR Name, DWORD Flags) override;
    STDMETHODIMP DeleteMemberByDispID(DISPID Id) override;
    STDMETHODIMP GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties) override;
    STDMETHODIMP GetMemberName(DISPID Id, BSTR *Name) override;
    STDMETHODIMP GetNextDispID(DWORD Flags, DISPID Id, DISPID *Next) override;
    STDMETHODIMP GetNameSpaceParent(IUnknown **Parent) override;

private:
    std::vector<DISPID> m_Builtins;
    bool m_Listed = false;
};

class VerbEnum : public IEnumOLEVERB
{
public:
    explicit VerbEnum(ULONG Position = 0) : m_Position(Position) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP Next(ULONG Count, OLEVERB *Verbs, ULONG *Fetched) override;
    STDMETHODIMP Skip(ULONG Count) override;
    STDMETHODIMP Reset() override;
    STDMETHODIMP Clone(IEnumOLEVERB **Copy) override;

private:
    virtual ~VerbEnum() = default;

    LONG m_Refs = 1;
    ULONG m_Position;
};

class SnapshotData : public IDataObject
{
public:
    void Add(CLIPFORMAT Format, const std::string &Bytes) { m_Items.emplace_back(Format, Bytes); }

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetData(FORMATETC *Format, STGMEDIUM *Medium) override;
    STDMETHODIMP GetDataHere(FORMATETC *Format, STGMEDIUM *Medium) override;
    STDMETHODIMP QueryGetData(FORMATETC *Format) override;
    STDMETHODIMP GetCanonicalFormatEtc(FORMATETC *In, FORMATETC *Out) override;
    STDMETHODIMP SetData(FORMATETC *, STGMEDIUM *, BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP EnumFormatEtc(DWORD Direction, IEnumFORMATETC **Formats) override;
    STDMETHODIMP DAdvise(FORMATETC *, DWORD, IAdviseSink *, DWORD *) override { return OLE_E_ADVISENOTSUPPORTED; }
    STDMETHODIMP DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    STDMETHODIMP EnumDAdvise(IEnumSTATDATA **) override { return OLE_E_ADVISENOTSUPPORTED; }

private:
    virtual ~SnapshotData() = default;
    const std::string *Find(const FORMATETC *Format) const;

    LONG m_Refs = 1;
    std::vector<std::pair<CLIPFORMAT, std::string>> m_Items;
};

class DropTarget : public IDropTarget
{
public:
    explicit DropTarget(Document *Owner);

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP DragEnter(IDataObject *Data, DWORD Keys, POINTL Point, DWORD *Effect) override;
    STDMETHODIMP DragOver(DWORD Keys, POINTL Point, DWORD *Effect) override;
    STDMETHODIMP DragLeave() override;
    STDMETHODIMP Drop(IDataObject *Data, DWORD Keys, POINTL Point, DWORD *Effect) override;

private:
    virtual ~DropTarget();
    static DWORD Choose(bool Accept, DWORD Allowed);

    LONG m_Refs = 1;
    Document *m_Owner;
    bool m_Accept = false;
};

class LoadCallback : public IBindStatusCallback,
                     public IServiceProvider,
                     public IWindowForBindingUI,
                     public IBindCallbackRedirect,
                     public IHttpNegotiate
{
public:
    LoadCallback(Document *Owner, const std::string &Url);

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP OnStartBinding(DWORD Reserved, IBinding *Binding) override;
    STDMETHODIMP GetPriority(LONG *Priority) override;
    STDMETHODIMP OnLowResource(DWORD Reserved) override;
    STDMETHODIMP OnProgress(ULONG Progress, ULONG Maximum, ULONG Status, LPCWSTR Text) override;
    STDMETHODIMP OnStopBinding(HRESULT Result, LPCWSTR Error) override;
    STDMETHODIMP GetBindInfo(DWORD *Flags, BINDINFO *Info) override;
    STDMETHODIMP OnDataAvailable(DWORD Flags, DWORD Size, FORMATETC *Format, STGMEDIUM *Medium) override;
    STDMETHODIMP OnObjectAvailable(REFIID Iid, IUnknown *Object) override;
    STDMETHODIMP QueryService(REFGUID Service, REFIID Iid, void **Object) override;
    STDMETHODIMP GetWindow(REFGUID Reason, HWND *Window) override;
    STDMETHODIMP Redirect(LPCWSTR Url, VARIANT_BOOL *Cancel) override;
    STDMETHODIMP BeginningTransaction(LPCWSTR Url, LPCWSTR Headers, DWORD, LPWSTR *Additional) override;
    STDMETHODIMP OnResponse(DWORD Code, LPCWSTR Headers, LPCWSTR Request, LPWSTR *Additional) override;

    void Chain(IBindStatusCallback *Previous);
    void SetPost(std::string &&Body, std::string &&ContentType);
    void Abort();

private:
    virtual ~LoadCallback();
    void Drain(IStream *Stream);

    LONG m_Refs = 1;
    Document *m_Owner;
    std::string m_Url;
    std::string m_Data;
    std::string m_Body;
    std::string m_ContentType;
    bool m_Post = false;
    IBindStatusCallback *m_Previous = nullptr;
    IBinding *m_Binding = nullptr;
    bool m_Done = false;
    bool m_Headers = false;
};

class Document : public BridgeImplIHTMLDocument2,
                 public BridgeImplIHTMLDocument3,
                 public BridgeOwner,
                 public IOleObject,
                 public IOleDocument,
                 public IOleDocumentView,
                 public IOleInPlaceObjectWindowless,
                 public IOleInPlaceActiveObject,
                 public IPersistStreamInit,
                 public IPersistMoniker,
                 public IConnectionPointContainer,
                 public ViewSink,
                 public PluginOwner,
                 public ScriptHostOwner
{
public:
    explicit Document(IUnknown *Outer = nullptr);
    virtual ~Document();
    bool Initialize();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return m_Outer ? m_Outer->AddRef() : InnerAddRef(); }
    STDMETHODIMP_(ULONG) Release() override { return m_Outer ? m_Outer->Release() : InnerRelease(); }
    HRESULT InnerQueryInterface(REFIID Iid, void **Object);
    ULONG InnerAddRef() { return InterlockedIncrement(&m_Refs); }
    ULONG InnerRelease();
    IUnknown *Inner() { return &m_Inner; }

    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    HRESULT NamesForFlags(LPOLESTR *Names, UINT Count, DWORD Flags, DISPID *Ids);
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                        UINT *ArgError) override;

    STDMETHODIMP get_Script(IDispatch **Value) override;
    STDMETHODIMP get_body(IHTMLElement **Value) override;
    STDMETHODIMP get_title(BSTR *Value) override;
    STDMETHODIMP put_title(BSTR Value) override;
    STDMETHODIMP get_readyState(BSTR *Value) override;
    STDMETHODIMP get_parentWindow(IHTMLWindow2 **Value) override;
    STDMETHODIMP get_location(IHTMLLocation **Value) override;
    STDMETHODIMP get_URL(BSTR *Value) override;
    STDMETHODIMP put_URL(BSTR Value) override;
    STDMETHODIMP getElementById(BSTR Id, IHTMLElement **Value) override;
    STDMETHODIMP get_documentElement(IHTMLElement **Value) override;

    STDMETHODIMP SetClientSite(IOleClientSite *Site) override;
    STDMETHODIMP GetClientSite(IOleClientSite **Site) override;
    STDMETHODIMP SetHostNames(LPCOLESTR, LPCOLESTR) override { return S_OK; }
    STDMETHODIMP Close(DWORD) override;
    STDMETHODIMP SetMoniker(DWORD Which, IMoniker *Moniker) override;
    STDMETHODIMP GetMoniker(DWORD Assign, DWORD Which, IMoniker **Moniker) override;
    STDMETHODIMP InitFromData(IDataObject *Data, BOOL, DWORD) override;
    STDMETHODIMP GetClipboardData(DWORD, IDataObject **Data) override;
    STDMETHODIMP DoVerb(LONG Verb, LPMSG, IOleClientSite *ActiveSite, LONG, HWND, LPCRECT Rect) override;
    STDMETHODIMP EnumVerbs(IEnumOLEVERB **Verbs) override;
    STDMETHODIMP Update() override { return S_OK; }
    STDMETHODIMP IsUpToDate() override { return S_OK; }
    STDMETHODIMP GetUserClassID(CLSID *Clsid) override;
    STDMETHODIMP GetUserType(DWORD, LPOLESTR *Type) override;
    STDMETHODIMP SetExtent(DWORD Aspect, SIZEL *Size) override;
    STDMETHODIMP GetExtent(DWORD Aspect, SIZEL *Size) override;
    STDMETHODIMP Advise(IAdviseSink *Sink, DWORD *Cookie) override;
    STDMETHODIMP Unadvise(DWORD Cookie) override;
    STDMETHODIMP EnumAdvise(IEnumSTATDATA **Advise) override;
    STDMETHODIMP GetMiscStatus(DWORD, DWORD *Status) override;
    STDMETHODIMP SetColorScheme(LOGPALETTE *Palette) override;

    STDMETHODIMP CreateView(IOleInPlaceSite *Site, IStream *State, DWORD, IOleDocumentView **View) override;
    STDMETHODIMP GetDocMiscStatus(DWORD *Status) override;
    STDMETHODIMP EnumViews(IEnumOleDocumentViews **Views, IOleDocumentView **View) override;

    STDMETHODIMP SetInPlaceSite(IOleInPlaceSite *Site) override;
    STDMETHODIMP GetInPlaceSite(IOleInPlaceSite **Site) override;
    STDMETHODIMP GetDocument(IUnknown **Unknown) override;
    STDMETHODIMP SetRect(LPRECT Rect) override;
    STDMETHODIMP GetRect(LPRECT Rect) override;
    STDMETHODIMP SetRectComplex(LPRECT View, LPRECT, LPRECT, LPRECT) override;
    STDMETHODIMP Show(BOOL Visible) override;
    STDMETHODIMP UIActivate(BOOL Activate) override;
    STDMETHODIMP Open() override;
    STDMETHODIMP CloseView(DWORD) override;
    STDMETHODIMP SaveViewState(LPSTREAM Stream) override;
    STDMETHODIMP ApplyViewState(LPSTREAM Stream) override;
    STDMETHODIMP Clone(IOleInPlaceSite *Site, IOleDocumentView **View) override;

    STDMETHODIMP GetWindow(HWND *Window) override;
    STDMETHODIMP ContextSensitiveHelp(BOOL Enter) override
    {
        m_HelpMode = Enter != FALSE;
        return S_OK;
    }
    STDMETHODIMP InPlaceDeactivate() override;
    STDMETHODIMP UIDeactivate() override;
    STDMETHODIMP SetObjectRects(LPCRECT Position, LPCRECT) override;
    STDMETHODIMP ReactivateAndUndo() override { return INPLACE_E_NOTUNDOABLE; }
    STDMETHODIMP OnWindowMessage(UINT, WPARAM, LPARAM, LRESULT *) override { return S_FALSE; }
    STDMETHODIMP GetDropTarget(IDropTarget **Target) override;

    STDMETHODIMP TranslateAccelerator(LPMSG) override { return S_FALSE; }
    STDMETHODIMP OnFrameWindowActivate(BOOL Activate) override;
    STDMETHODIMP OnDocWindowActivate(BOOL) override { return S_OK; }
    STDMETHODIMP ResizeBorder(LPCRECT, IOleInPlaceUIWindow *, BOOL) override { return S_OK; }
    STDMETHODIMP EnableModeless(BOOL) override { return S_OK; }

    STDMETHODIMP GetClassID(CLSID *Clsid) override;
    STDMETHODIMP IsDirty() override { return S_FALSE; }
    STDMETHODIMP Load(LPSTREAM Stream) override;
    STDMETHODIMP Save(LPSTREAM Stream, BOOL ClearDirty) override;
    STDMETHODIMP GetSizeMax(ULARGE_INTEGER *Size) override;
    STDMETHODIMP InitNew() override;

    STDMETHODIMP Load(BOOL, IMoniker *Moniker, LPBC, DWORD) override;
    HRESULT LoadMoniker(IMoniker *Moniker, LPBC Bind);
    void TakeClientSite(IBindCtx *Bind);
    void SetMhtml() { m_Mhtml = true; }
    void SetFrameParent(IHTMLWindow2 *Parent)
    {
        assert(!m_FrameParent);
        if (Parent)
            Parent->AddRef();
        m_FrameParent = Parent;
    }
    IHTMLWindow2 *FrameParent() const { return m_FrameParent; }
    HRESULT SetupEditMode();
    HRESULT EnterDesignMode();
    STDMETHODIMP put_designMode(BSTR Value) override;
    STDMETHODIMP Save(IMoniker *Moniker, LPBC Context, BOOL Remember) override;
    STDMETHODIMP SaveCompleted(IMoniker *Moniker, LPBC) override;
    STDMETHODIMP GetCurMoniker(IMoniker **Moniker) override;

    STDMETHODIMP EnumConnectionPoints(IEnumConnectionPoints **Points) override;
    STDMETHODIMP FindConnectionPoint(REFIID Iid, IConnectionPoint **Point) override;

    void External(ExternalCall &Call) override;
    void StateChanged(const std::string &State) override;
    static VOID CALLBACK NavigateThunk(PVOID Context, PCSTR Url, PCSTR Body, SIZE_T BodyLength, PCSTR ContentType);
    void Navigate(const std::string &Url, std::string &&Body, std::string &&ContentType, bool Post);
    void NotifyChanged(DISPID Id);
    void ScriptFailed(const ScriptError &Error) override;
    bool ShowMessage(HWND Window, const std::wstring &Text, const std::wstring &Caption, UINT Type, LRESULT &Result) override;
    double HostObject(IUnknown *Object) override { return RegisterHost(Object); }
    IUnknown *FrameOwner() override
    {
        IHTMLWindow2 *Window = nullptr;

        return SUCCEEDED(get_parentWindow(&Window)) ? Window : nullptr;
    }
    bool FrameNavigating(IUnknown *Frame, std::string &Url, bool First) override;
    void FrameNavigated(IUnknown *Frame) override;
    void FrameLoaded(IUnknown *Frame, const std::string &Url) override;
    void FrameState(const std::string &Id, const std::string &State) override
    {
        ScriptValue Ignored;

        RunHook(("__lntFrameState(" + Quote(Id) + ", " + Quote(State) + ")").c_str(), Ignored);
    }
    PluginHost *FindPlugin(double Handle);
    HWND PluginParent() override { return m_View; }
    void PluginFrame(IOleInPlaceFrame **Frame, IOleInPlaceUIWindow **Window, OLEINPLACEFRAMEINFO *Info) override;
    std::wstring PluginBaseUrl() override { return Utf8ToWide(m_Url); }
    HRESULT PluginService(REFGUID Service, REFIID Iid, void **Object) override;
    HRESULT PluginContainer(IOleContainer **Container) override;
    HRESULT ScriptWindow(IDispatch **Window) override;
    HRESULT ScriptServices(REFGUID Service, REFIID Iid, void **Object) override;
    HWND ScriptWindowHandle() override { return m_View; }
    HRESULT RunForeignScript(const std::wstring &Language, const std::wstring &Code, VARIANT *Result);
    void CloseForeignScripts();
    HRESULT ForeignGlobal(BSTR Name, DWORD Flags, ULONG *Engine, DISPID *Id)
    {
        return m_ScriptHost ? m_ScriptHost->FindGlobalName(Name, Flags, Engine, Id) : DISP_E_UNKNOWNNAME;
    }
    HRESULT ForeignInvoke(ULONG Engine, DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                          EXCEPINFO *Exception, IServiceProvider *Caller)
    {
        return m_ScriptHost ? m_ScriptHost->InvokeGlobal(Engine, Id, Lcid, Flags, Params, Result, Exception, Caller)
                            : DISP_E_MEMBERNOTFOUND;
    }
    HRESULT QueryForeignSite(REFIID Iid, void **Object)
    {
        return m_ScriptHost ? m_ScriptHost->QueryFirstSite(Iid, Object) : E_NOINTERFACE;
    }

    HRESULT BridgeQueryInterface(REFIID Iid, void **Object) override { return QueryInterface(Iid, Object); }
    ULONG BridgeAddRef() override { return AddRef(); }
    ULONG BridgeRelease() override { return Release(); }
    HRESULT BridgeNames(REFIID, LPOLESTR *Names, UINT Count, DISPID *Ids) override
    {
        return GetIDsOfNames(IID_NULL, Names, Count, 0, Ids);
    }
    HRESULT BridgeDispatch(void *Object, REFIID Iid, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                           EXCEPINFO *Exception, UINT *ArgError) override
    {
        const BridgeEntry *Entry = m_Typed.Owner(Id);
        HRESULT hr;

        if (Entry && !IsEqualIID(*Entry->Iid, Iid))
            return Invoke(Id, IID_NULL, 0, Flags, Params, Result, Exception, ArgError);
        hr = BridgeInvoke(Object, Iid, Id, Flags, Params, Result, Exception, ArgError);
        if (hr == DISP_E_MEMBERNOTFOUND && !Entry)
            hr = Invoke(Id, IID_NULL, 0, Flags, Params, Result, Exception, ArgError);
        return hr;
    }
    HRESULT Bridge(const char *Interface, const char *Name, BridgeKind Kind, VARIANT *Args, UINT Count,
                   VARIANT *Result) override
    {
        return BridgeCall("document", Interface, Name, Kind, Args, Count, Result);
    }
    HRESULT BridgeCall(const std::string &Target, const char *Interface, const char *Name, BridgeKind Kind,
                       VARIANT *Args, UINT Count, VARIANT *Result);
    HRESULT WrapObject(double Handle, VARIANT *Result, bool Shared = true);
    void ObjectGone(double Handle, ScriptObject *Object);

    bool Evaluate(const std::string &Code, ScriptValue &Result, bool Report = false);
    HRESULT DynamicIds(const std::string &Target, LPOLESTR *Names, UINT Count, DISPID *Ids);
    HRESULT DynamicId(const std::string &Target, const std::string &Name, bool Ensure, DISPID *Id);
    HRESULT DynamicNext(const std::string &Target, DISPID Id, DISPID *Next);
    HRESULT DynamicDelete(const std::string &Target, const std::string &Name);
    bool DynamicName(DISPID Id, std::string &Name);
    HRESULT DynamicInvoke(const std::string &Target, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result);
    HRESULT ToVariant(const ScriptValue &Value, VARIANT *Result);
    HRESULT ToElement(const ScriptValue &Value, IHTMLElement **Result);
    HRESULT CallScript(double Reference, DISPPARAMS *Params, VARIANT *Result);
    IDispatch *External();
    void WindowGone() { m_Window = nullptr; }
    HRESULT GetNode(IHTMLDocument2 **Value);
    void NodeGone() { m_Node = nullptr; }
    bool IsNode(IUnknown *Object);
    SIZEL Extent() const { return m_Extent; }
    void Draw(HDC Dc, const RECT &Bounds);
    void Start();
    void NotifyInPlace();
    HWND View() const { return m_View; }
    const LOGPALETTE *Palette() const { return m_Palette.empty() ? nullptr : (const LOGPALETTE *)m_Palette.data(); }
    HRESULT Markup(std::string &Text);
    void LoadData(const std::string &Html);
    void ReadHeaders(IBinding *Binding);
    void SetContentType(PCWSTR ContentType);
    HRESULT NodeInterface(REFIID Iid, void **Object);
    HRESULT XmlDocument(const std::string &Text, IDispatch **Result);
    bool NotifyWindowClosing();
    void BroadcastStorage(const std::string &Code);
    void SendHeadCommands(IOleCommandTarget *Target);
    bool NavigateExternal(LoadCallback *Callback, PCWSTR ContentType, const std::string &Url);
    void CommitNavigation(LoadCallback *Callback);
    void DropNavigation();
    bool ConfirmLeave(const std::wstring &Message);
    void ApplyScroll(int Y);
    void Reload();
    void LoadFinished(LoadCallback *Callback, HRESULT Result, const std::string &Data, const std::string &Url);
    HRESULT NavigateTo(const std::wstring &Url);
    HWND BindingWindow() const;
    HRESULT SuperNavigate(BSTR Url, VARIANT *PostData, VARIANT *Headers, ULONG Flags);
    HRESULT HostNavigate(const std::string &Target, BSTR Url, bool Replace);
    HRESULT Refresh(DWORD Option, VARIANT *In, VARIANT *Out, bool AskHost);
    void TranslateHostUrl(std::wstring &Url);
    bool IsMainLocation(const std::string &Target);
    bool TravelLogEntries(DWORD &Entries);
    const std::string &CurrentUrl() const { return m_Url; }

private:
    friend class OleControl;
    friend class CommandTarget;
    friend class ServiceProvider;
    friend class WindowForBindingUI;
    friend class MarkupServices;
    friend class CustomDoc;
    friend class PersistFile;
    friend class PersistHistory;
    friend class HlinkTarget;

    enum class UserMode
    {
        Unknown,
        Browse,
        Edit
    };

    static LRESULT CALLBACK ParkingProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam);
    static LRESULT CALLBACK FrameProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam);
    static VOID CALLBACK UpdateTimerProc(HWND Hwnd, UINT, UINT_PTR, DWORD);

    IOleCommandTarget *ClientCommandTarget();
    void ReleaseHostServices();
    void PrepareForBinding(IMoniker *Moniker, const std::string &Url);
    void CallDocView84();
    void QueryLoadAmbients();
    void ExecNavigateWindow();
    HRESULT ScriptNavigate(const std::wstring &Url);
    void ScriptUrlTask();
    HRESULT NavigateUrl(const std::wstring &Url, bool Post, std::string &&Body, std::string &&ContentType,
                        bool Replace, bool FromHistory = false);
    void UpdateHistory();
    void NavigateTask();
    void ExecDocView37();
    void QueryPendingUrl();
    void QueueDownload(const std::wstring &Url, bool SetDownload);
    void ProgressTask();
    void DownloadingTask();
    void SetDownloadState(LONG State);
    void SetProgress(IOleCommandTarget *Target);
    void SetStatusText(PCWSTR Text);
    void UpdateDoc(DWORD Flags);
    void UpdateTitle();
    void OnUpdateTimer();
    HRESULT ActivateWindow();
    void NotifyFocus();
    void ParseComplete();
    void DocObjLoad();
    void LoadCompleted();

    int DescribeMember(IDispatch *Target, DISPID Id);
    void InvokeMember(IDispatch *Target, DISPID Id, ExternalCall &Call);
    void InvokeForeignGlobal(ExternalCall &Call);
    void InvokeThis(IDispatch *Target, DISPID Id, ExternalCall &Call);
    void Enumerate(IDispatch *Target, ExternalCall &Call);
    void NextItem(IUnknown *Object, ExternalCall &Call);
    double RegisterHost(IUnknown *Object);
    IUnknown *FindHost(double Handle);
    void ReleaseHost(double Handle);
    void ReleaseHosts();
    void PluginCall(ExternalCall &Call);
    void ReleasePlugins();
    bool RunHook(const char *Code, ScriptValue &Result);
    HRESULT SetBlankMoniker();
    void SetMoniker(IMoniker *Moniker);
    void LockContainer(bool Lock);

    std::string Literal(const VARIANT &Value);
    ScriptValue FromVariant(const VARIANT &Value);
    HRESULT GetString(const std::string &Code, BSTR *Value);
    void BeginLoad(const std::string &Data, const std::string &Url);
    void SetState(READYSTATE State);
    void FireStateEvents();
    void FreezeEvents(bool Freeze);
    void Raise(std::function<void()> &&Event);
    void StopLoading();
    void Register(IMoniker *Moniker);
    void Revoke();
    void CloseFrame();
    HRESULT Activate(IOleInPlaceSite *Site, LPCRECT Rect, bool UI);
    void ReleaseSite();

    class InnerUnknown : public IUnknown
    {
    public:
        explicit InnerUnknown(Document *Owner) : m_Owner(Owner) {}

        STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
        STDMETHODIMP_(ULONG) AddRef() override { return m_Owner->InnerAddRef(); }
        STDMETHODIMP_(ULONG) Release() override { return m_Owner->InnerRelease(); }

    private:
        Document *m_Owner;
    };

    LONG m_Refs = 1;
    IUnknown *m_Outer;
    InnerUnknown m_Inner{ this };
    ConnectionPoint m_DispatchPoint{ static_cast<IHTMLDocument2 *>(this), IID_IDispatch };
    ConnectionPoint m_NotifyPoint{ static_cast<IHTMLDocument2 *>(this), IID_IPropertyNotifySink };
    ConnectionPoint m_EventsPoint{ static_cast<IHTMLDocument2 *>(this), DIID_HTMLDocumentEvents };
    ConnectionPoint m_Events2Point{ static_cast<IHTMLDocument2 *>(this), DIID_HTMLDocumentEvents2 };
    ViewObject m_ViewObject{ this };
    ObjectWithSite m_ObjectWithSite{ this };
    OleControl m_OleControl{ this };
    CommandTarget m_CommandTarget{ this };
    ServiceProvider m_ServiceProvider{ this };
    WindowForBindingUI m_BindingUI{ this };
    MarkupServices m_MarkupServices{ this };
    CustomDoc m_CustomDoc{ this };
    ObjectSafety m_ObjectSafety{ this };
    OleContainer m_OleContainer{ this };
    TargetContainer m_TargetContainer{ this };
    SupportErrorInfo m_SupportErrorInfo{ this };
    ClassInfo m_ClassInfo{ this };
    PersistFile m_PersistFile{ this };
    PersistHistory m_PersistHistory{ this };
    MonikerProp m_MonikerProp{ this };
    HlinkTarget m_HlinkTarget{ this };
    DispatchEx m_DispatchEx{ this };
    BridgeSet m_Bridges;
    TypedNames m_Typed;
    std::map<double, ScriptObject *> m_Objects;
    bool m_CustomUI = false;
    SRWLOCK m_HostLock = SRWLOCK_INIT;
    std::map<double, IUnknown *> m_Hosts;
    double m_NextHost = 1;
    LONG m_DownloadControl = 0;
    IOleAdviseHolder *m_AdviseHolder = nullptr;
    SIZEL m_Extent = { 1, 1 };
    HWND m_Parking = nullptr;
    bool m_ProgressQueued = false;
    bool m_DownloadQueued = false;
    HWND m_View = nullptr;
    IOleClientSite *m_Site = nullptr;
    IDocHostUIHandler *m_UIHandler = nullptr;
    IOleInPlaceSite *m_ViewSite = nullptr;
    IOleInPlaceSite *m_ActiveSite = nullptr;
    IOleInPlaceFrame *m_Frame = nullptr;
    IOleInPlaceUIWindow *m_UIWindow = nullptr;
    OLEINPLACEFRAMEINFO m_FrameInfo = {};
    std::map<double, PluginHost *> m_Plugins;
    std::unique_ptr<ScriptHost> m_ScriptHost;
    HostSecurityManager *m_HostSecurity = nullptr;
    Window *m_Window = nullptr;
    DocumentNode *m_Node = nullptr;
    RECT m_Rect = {};
    bool m_InPlaceActive = false;
    bool m_UIActive = false;
    bool m_Pending = false;
    bool m_Started = false;
    bool m_Written = false;
    bool m_EmptyLoad = false;
    bool m_StreamLoad = false;
    enum class BindMode
    {
        Load,
        Navigated,
        Refresh
    };
    BindMode m_BindMode = BindMode::Load;
    bool m_RefreshLoad = false;
    bool m_PendingReplace = false;
    bool m_PendingHistory = false;
    bool m_HistoryLoad = false;
    std::string m_AddressUrl;
    std::string m_PendingAddress;
    IMoniker *m_PendingNavigate = nullptr;
    bool m_PendingPost = false;
    std::string m_PendingBody;
    std::string m_PendingContentType;
    std::string m_PendingReferrer;
    bool m_NavigatedLoad = false;
    std::wstring m_ScriptUrl;
    bool m_Mhtml = false;
    IMoniker *m_Moniker = nullptr;
    IMoniker *m_CommitMoniker = nullptr;
    std::string m_CommitUrl;
    bool m_ContainerLocked = false;
    std::string m_Html;
    std::string m_Url = "about:blank";
    READYSTATE m_State = READYSTATE_UNINITIALIZED;
    std::vector<std::string> m_Names;
    IMoniker *m_OleMonikers[OLEWHICHMK_OBJFULL] = {};
    DWORD m_RotCookie = 0;
    std::vector<BYTE> m_Palette;
    bool m_HelpMode = false;
    HACCEL m_Accel = nullptr;
    LONG m_EventFreeze = 0;
    std::vector<std::function<void()>> m_Held;
    LoadCallback *m_Loading = nullptr;
    DocumentInfo m_Info;
    std::string m_NextReferrer;
    int m_NextNavigationType = 0;
    bool m_NextPost = false;
    std::string m_NextBody;
    std::string m_NextContentType;
    HWND m_OpenFrame = nullptr;
    int m_PendingScroll = -1;
    IBrowserService *m_BrowserService = nullptr;
    ITravelLog *m_TravelLog = nullptr;
    IDocObjectService *m_DocObjectService = nullptr;
    IHTMLWindow2 *m_FrameParent = nullptr;
    IWebBrowser2 *m_WebBrowser = nullptr;
    bool m_HostUISetup = false;
    UserMode m_UserMode = UserMode::Unknown;
    LONG m_DownloadState = 0;
    DWORD m_Update = 0;
    bool m_RequestUIActivate = false;
    bool m_WindowActive = false;
    bool m_WindowCreated = false;
    bool m_Focus = false;
    std::wstring m_DownloadingUrl;
    bool m_SetDownload = false;
};

BridgeSet::~BridgeSet()
{
    for (auto &Item : m_Items)
        delete Item.second;
}

IUnknown *
BridgeSet::Find(const BridgeEntry *Entry, BridgeOwner *Owner)
{
    BridgeBase *Found = nullptr;

    if (!Entry)
        return nullptr;
    AcquireSRWLockExclusive(&m_Lock);
    auto It = m_Items.find(Entry);
    if (It != m_Items.end())
    {
        Found = It->second;
    }
    else
    {
        Found = Entry->Create(Owner);
        if (Found)
            m_Items[Entry] = Found;
    }
    ReleaseSRWLockExclusive(&m_Lock);
    return Found ? Found->Unknown() : nullptr;
}

IUnknown *
BridgeSet::Find(REFIID Iid, BridgeOwner *Owner, const std::vector<std::string> &Allowed)
{
    const BridgeEntry *Entry = FindBridge(Iid);

    if (!Entry || std::find(Allowed.begin(), Allowed.end(), Entry->Name) == Allowed.end())
        return nullptr;
    return Find(Entry, Owner);
}

HRESULT
TypedNames::Lookup(const std::vector<std::string> &Interfaces, LPOLESTR *Names, UINT Count, DISPID *Ids)
{
    if (!Names || !Ids || !Count)
        return DISP_E_UNKNOWNNAME;
    for (const std::string &Name : Interfaces)
    {
        const BridgeEntry *Entry = FindBridge(Name);

        if (!Entry || FAILED(BridgeIds(*Entry->Iid, Names, Count, Ids)))
            continue;
        AcquireSRWLockExclusive(&m_Lock);
        m_Ids.emplace(Ids[0], Entry);
        ReleaseSRWLockExclusive(&m_Lock);
        return S_OK;
    }
    return DISP_E_UNKNOWNNAME;
}

const BridgeEntry *
TypedNames::Owner(DISPID Id)
{
    const BridgeEntry *Entry = nullptr;

    AcquireSRWLockShared(&m_Lock);
    auto It = m_Ids.find(Id);
    if (It != m_Ids.end())
        Entry = It->second;
    ReleaseSRWLockShared(&m_Lock);
    return Entry;
}

const BridgeEntry *
TypedNames::Resolve(const std::vector<std::string> &Interfaces, DISPID Id)
{
    const BridgeEntry *Entry = Owner(Id);

    if (Entry || (Id <= 0 && Id >= -20) || Id >= LNTWEB_DISPID_FOREIGN)
        return Entry;
    for (const std::string &Name : Interfaces)
    {
        Entry = FindBridge(Name);
        if (!Entry || !BridgeHasMember(*Entry->Iid, Id))
            continue;
        AcquireSRWLockExclusive(&m_Lock);
        m_Ids.emplace(Id, Entry);
        ReleaseSRWLockExclusive(&m_Lock);
        return Entry;
    }
    return nullptr;
}

static HRESULT
ExMemberProperties(Document *Owner, ITypeInfo *Info, const std::string &Target, DISPID Id, DWORD Fetch,
                   DWORD *Properties)
{
    std::string Name;
    ScriptValue Kind;
    DWORD Can = 0;

    if (!Properties)
        return E_POINTER;
    *Properties = 0;
    if (Owner->DynamicName(Id, Name))
    {
        if (!Owner->Evaluate("(function (o, k) { return k in o ? typeof o[k] : null; })(Object(" + Target + "), " +
                                 Quote(Name) + ")",
                             Kind))
            return E_FAIL;
        if (Kind.Type != ScriptValue::Kind::String)
            return DISP_E_MEMBERNOTFOUND;
        Can = fdexPropCanGet | fdexPropCanPut | (Kind.Text == "function" ? fdexPropCanCall : 0);
        *Properties = MemberProperties(Can, Fetch);
        return S_OK;
    }
    if (!FindMember(Info, Id, Can, nullptr))
        return DISP_E_MEMBERNOTFOUND;
    *Properties = MemberProperties(Can, Fetch);
    return S_OK;
}

static HRESULT
ExMemberName(Document *Owner, ITypeInfo *Info, DISPID Id, BSTR *Name)
{
    std::string Text;
    DWORD Can = 0;

    if (!Name)
        return E_POINTER;
    *Name = nullptr;
    if (Owner->DynamicName(Id, Text))
    {
        *Name = ToBstr(Text);
        return *Name ? S_OK : E_OUTOFMEMORY;
    }
    if (!FindMember(Info, Id, Can, Name) || !*Name)
        return DISP_E_MEMBERNOTFOUND;
    return S_OK;
}

static HRESULT
ExNextDispID(Document *Owner, ITypeInfo *Info, const std::string &Target, std::vector<DISPID> &Builtins, bool &Listed,
             DISPID Id, DISPID *Next)
{
    std::string Name;
    size_t Index = 0;

    if (!Next)
        return E_POINTER;
    *Next = DISPID_STARTENUM;
    if (!Listed)
    {
        ListMembers(Info, Builtins);
        Listed = true;
    }
    if (Id != DISPID_STARTENUM && Owner->DynamicName(Id, Name))
        return Owner->DynamicNext(Target, Id, Next);
    if (Id != DISPID_STARTENUM)
    {
        auto Found = std::find(Builtins.begin(), Builtins.end(), Id);
        if (Found == Builtins.end())
            return DISP_E_MEMBERNOTFOUND;
        Index = (size_t)(Found - Builtins.begin()) + 1;
    }
    if (Index < Builtins.size())
    {
        *Next = Builtins[Index];
        return S_OK;
    }
    return Owner->DynamicNext(Target, DISPID_STARTENUM, Next);
}

static HRESULT
ExDeleteByDispID(Document *Owner, ITypeInfo *Info, const std::string &Target, DISPID Id)
{
    std::string Name;
    DWORD Can = 0;

    if (Owner->DynamicName(Id, Name))
        return Owner->DynamicDelete(Target, Name);
    return FindMember(Info, Id, Can, nullptr) ? S_FALSE : DISP_E_MEMBERNOTFOUND;
}

ScriptObject::ScriptObject(Document *Owner, double Handle, std::vector<std::string> &&Interfaces)
    : m_Owner(Owner), m_Handle(Handle), m_Interfaces(std::move(Interfaces))
{
    m_Owner->AddRef();
}

ScriptObject::~ScriptObject()
{
    delete m_EventsPoint;
    delete m_Events2Point;
    m_Owner->ObjectGone(m_Handle, this);
    m_Owner->Release();
}

bool
ScriptObject::TryAddRef()
{
    for (LONG Refs = m_Refs; Refs > 0; Refs = m_Refs)
    {
        if (InterlockedCompareExchange(&m_Refs, Refs + 1, Refs) == Refs)
            return true;
    }
    return false;
}

static bool LegacyDispatchMode(Document *Owner);

class RangeCommands final : public IOleCommandTarget
{
public:
    explicit RangeCommands(ScriptObject *Range) : m_Range(Range) { m_Range->AddRef(); }

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (!IsEqualIID(Iid, IID_IOleCommandTarget))
            return m_Range->QueryInterface(Iid, Object);
        *Object = static_cast<IOleCommandTarget *>(this);
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
        {
            m_Range->Release();
            delete this;
        }
        return Refs;
    }
    STDMETHODIMP QueryStatus(const GUID *Group, ULONG Count, OLECMD *Commands, OLECMDTEXT *) override
    {
        if (!Group || !IsEqualGUID(*Group, CGID_MSHTML))
            return OLECMDERR_E_UNKNOWNGROUP;
        if (Count && !Commands)
            return E_POINTER;
        for (ULONG Index = 0; Index < Count; Index++)
            Commands[Index].cmdf = Commands[Index].cmdID == IDM_INDENT ? OLECMDF_SUPPORTED | OLECMDF_ENABLED : 0;
        return S_OK;
    }
    STDMETHODIMP Exec(const GUID *Group, DWORD Id, DWORD, VARIANT *, VARIANT *) override
    {
        ScriptValue Done;

        if (!Group || !IsEqualGUID(*Group, CGID_MSHTML))
            return OLECMDERR_E_UNKNOWNGROUP;
        /* TODO: text range commands other than IDM_INDENT */
        if (Id != IDM_INDENT)
            return OLECMDERR_E_NOTSUPPORTED;
        return m_Range->Apply("__lntRangeIndent", Done) ? S_OK : E_FAIL;
    }

private:
    LONG m_Refs = 1;
    ScriptObject *m_Range;
};

STDMETHODIMP
ScriptObject::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_LntWebObject))
        *Object = static_cast<IDispatch *>(this);
    else if (IsEqualIID(Iid, IID_IDispatchEx))
        *Object = static_cast<IDispatchEx *>(this);
    else if (IsEqualIID(Iid, IID_IMarkupContainer) &&
             std::find(m_Interfaces.begin(), m_Interfaces.end(), "IHTMLDocument2") != m_Interfaces.end())
        *Object = static_cast<IMarkupContainer *>(this);
    else if (IsEqualIID(Iid, IID_IConnectionPointContainer) &&
             std::find(m_Interfaces.begin(), m_Interfaces.end(), "IHTMLElement") != m_Interfaces.end())
        *Object = static_cast<IConnectionPointContainer *>(this);
    else if ((IsEqualIID(Iid, IID_IProvideClassInfo) || IsEqualIID(Iid, IID_IProvideClassInfo2) ||
              IsEqualIID(Iid, IID_IProvideMultipleClassInfo)) &&
             std::find(m_Interfaces.begin(), m_Interfaces.end(), "IHTMLElement") != m_Interfaces.end())
    {
        std::string Name;

        if (!DispName(Name))
            return E_NOINTERFACE;
        return BridgeClassInfo(static_cast<IDispatch *>(this), Utf8ToWide(Name), Iid, Object);
    }
    else if (IsEqualIID(Iid, IID_IEventTarget) && LegacyDispatchMode(m_Owner))
        return E_NOINTERFACE;
    else if (IsEqualIID(Iid, IID_IOleCommandTarget) &&
             std::find(m_Interfaces.begin(), m_Interfaces.end(), "IHTMLTxtRange") != m_Interfaces.end())
    {
        RangeCommands *Commands = new (std::nothrow) RangeCommands(this);

        if (!Commands)
            return E_OUTOFMEMORY;
        *Object = static_cast<IOleCommandTarget *>(Commands);
        return S_OK;
    }
    else
    {
        const BridgeEntry *Entry = FindBridge(Iid);

        if (!Entry || std::find(m_Interfaces.begin(), m_Interfaces.end(), std::string("!") + Entry->Name) == m_Interfaces.end())
            *Object = m_Bridges.Find(Iid, this, m_Interfaces);
    }
    if (!*Object)
    {
        std::wstring DispInterface;
        std::string Name;

        if (SUCCEEDED(BridgeDispInterfaceName(Iid, DispInterface)) && DispName(Name) && Utf8ToWide(Name) == DispInterface)
        {
            *Object = static_cast<IDispatch *>(this);
        }
    }
    if (!*Object)
    {
        PluginHost *Plugin = m_Owner->FindPlugin(m_Handle);

        if (Plugin)
        {
            IUnknown *Control = nullptr;
            HRESULT hr = Plugin->QueryControl(Iid, (void **)&Control);

            Plugin->Release();
            if (SUCCEEDED(hr))
            {
                hr = WrapInterface(Control, static_cast<IDispatch *>(this), (IUnknown **)Object);
                Control->Release();
                return hr;
            }
        }
        Trace("object QI miss " + GuidText(Iid) + (m_Interfaces.empty() ? std::string() : " on " + m_Interfaces[0]));
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP
ScriptObject::EnumConnectionPoints(IEnumConnectionPoints **Points)
{
    IConnectionPoint *Ignored = nullptr;

    if (!Points)
        return E_POINTER;
    *Points = nullptr;
    if (SUCCEEDED(FindConnectionPoint(DIID_HTMLElementEvents, &Ignored)))
        Ignored->Release();
    if (!m_EventsPoint || !m_Events2Point)
        return E_OUTOFMEMORY;
    *Points = new (std::nothrow) lntweb::EnumConnectionPoints({ m_EventsPoint, m_Events2Point });
    return *Points ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
ScriptObject::FindConnectionPoint(REFIID Iid, IConnectionPoint **Point)
{
    ScriptValue Ignored;

    if (!Point)
        return E_POINTER;
    *Point = nullptr;
    if (!m_EventsPoint)
        m_EventsPoint = new (std::nothrow) ConnectionPoint(static_cast<IDispatch *>(this), DIID_HTMLElementEvents);
    if (!m_Events2Point)
        m_Events2Point = new (std::nothrow) ConnectionPoint(static_cast<IDispatch *>(this), DIID_HTMLElementEvents2);
    if (!m_EventsPoint || !m_Events2Point)
        return E_OUTOFMEMORY;
    for (ConnectionPoint *Candidate : { m_EventsPoint, m_Events2Point })
    {
        if (IsEqualIID(Iid, Candidate->Iid()))
        {
            m_Owner->Evaluate("__lntSinkListen(" + NumberLiteral(m_Handle) + ")", Ignored);
            *Point = Candidate;
            AddRef();
            return S_OK;
        }
    }
    return CONNECT_E_NOCONNECTION;
}

bool
ScriptObject::FireSinks(const std::string &Type, IDispatch *Event)
{
    DISPID Id;
    bool Cancel = false;

    if (!m_EventsPoint || !m_Events2Point)
        return false;
    AddRef();
    if (SUCCEEDED(BridgeEventId(DIID_HTMLElementEvents, Type, &Id)))
        Cancel = m_EventsPoint->Fire(Id, nullptr);
    if (Event && SUCCEEDED(BridgeEventId(DIID_HTMLElementEvents2, Type, &Id)))
        Cancel = m_Events2Point->Fire(Id, Event) || Cancel;
    Release();
    return Cancel;
}

STDMETHODIMP_(ULONG)
ScriptObject::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
ScriptObject::GetTypeInfoCount(UINT *Count)
{
    if (!Count)
        return E_INVALIDARG;
    *Count = m_Interfaces.empty() || !FindBridge(m_Interfaces[0]) ? 0 : 1;
    return S_OK;
}

STDMETHODIMP
ScriptObject::GetTypeInfo(UINT Index, LCID, ITypeInfo **Info)
{
    const BridgeEntry *Entry = m_Interfaces.empty() ? nullptr : FindBridge(m_Interfaces[0]);
    std::string Name;

    if (!Info)
        return E_INVALIDARG;
    *Info = nullptr;
    if (!Entry)
        return DISP_E_BADINDEX;
    if (Index)
        return DISP_E_BADINDEX;
    if (DispName(Name) && SUCCEEDED(BridgeNamedTypeInfo(Utf8ToWide(Name), Info)))
    {
        return S_OK;
    }
    return BridgeTypeInfo(*Entry->Iid, Index, Info);
}

static bool LegacyDispatchMode(Document *Owner);

static bool
SelectorHidden(Document *Owner, const BridgeEntry *Entry, DWORD Flags)
{
    return Entry && (!strcmp(Entry->Name, "IElementSelector") || !strcmp(Entry->Name, "IDocumentSelector")) &&
           (Flags >> 28) < 2 && LegacyDispatchMode(Owner);
}

static bool
AriaMember(const BridgeEntry *Entry)
{
    return Entry && (!strcmp(Entry->Name, "IHTMLElement5") || !strcmp(Entry->Name, "IHTMLElement7"));
}

static bool
QuirksHidden(Document *Owner, const BridgeEntry *Entry, LPOLESTR Name)
{
    ScriptValue Mode;
    double Below;

    if (!Entry || (strcmp(Entry->Name, "IHTMLElement5") && strcmp(Entry->Name, "IHTMLElement6") &&
                   strcmp(Entry->Name, "IHTMLElement7")))
        return false;
    if (!_wcsicmp(Name, L"hasAttribute"))
        Below = 8;
    else if (!_wcsnicmp(Name, L"onmspointer", 11))
        Below = 9;
    else
        return false;
    return Owner->Evaluate("__lntDocumentMode()", Mode) && Mode.Type == ScriptValue::Kind::Number && Mode.Number < Below;
}

static HRESULT
TypedElementId(Document *Owner, TypedNames &Typed, const std::vector<std::string> &Interfaces, LPOLESTR Name, DWORD Flags,
               DISPID *Id, const std::string &Target)
{
    static const WCHAR *const AttrOnly[] = { L"formaction", L"formenctype", L"formmethod", L"formnovalidate", L"formtarget",
                                             L"bgcolor", L"nofocusrect", L"align", L"codebase", L"type", L"cite", L"width",
                                             L"cache", L"datetime" };
    ScriptValue Only;

    if (!wcsncmp(Name, L"aria-", 5) || !wcscmp(Name, L"x-ms-acceleratorkey"))
    {
        std::wstring Plain;
        LPOLESTR Alias;

        for (const WCHAR *Character = Name; *Character; Character++)
        {
            if (*Character != L'-')
                Plain += *Character;
        }
        Alias = &Plain[0];
        if (SUCCEEDED(Typed.Lookup(Interfaces, &Alias, 1, Id)) && AriaMember(Typed.Owner(*Id)))
            return S_OK;
        *Id = DISPID_UNKNOWN;
        return S_FALSE;
    }
    if (FAILED(Typed.Lookup(Interfaces, &Name, 1, Id)))
        return S_FALSE;
    if (std::any_of(std::begin(AttrOnly), std::end(AttrOnly), [Name](const WCHAR *Item) { return !_wcsicmp(Item, Name); }) &&
        Owner->Evaluate("__lntAttrOnlyName(" + Target + ", " + Quote(WideToUtf8(Name)) + ")", Only) &&
        Only.Type == ScriptValue::Kind::Boolean && Only.Boolean)
    {
        *Id = DISPID_UNKNOWN;
        return DISP_E_UNKNOWNNAME;
    }
    if (!SelectorHidden(Owner, Typed.Owner(*Id), Flags) && !QuirksHidden(Owner, Typed.Owner(*Id), Name) &&
        !(AriaMember(Typed.Owner(*Id)) && ((!_wcsnicmp(Name, L"aria", 4) && Name[4]) || !_wcsicmp(Name, L"xmsAcceleratorKey"))))
        return S_OK;
    *Id = DISPID_UNKNOWN;
    return DISP_E_UNKNOWNNAME;
}

STDMETHODIMP
ScriptObject::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    if (!Names || !Ids)
        return E_INVALIDARG;
    if (!Count)
        return S_OK;
    HRESULT Typed = TypedElementId(m_Owner, m_Typed, m_Interfaces, Names[0], 0, Ids, Target());

    if (Typed != S_FALSE)
        return Typed;
    return m_Owner->DynamicIds(Target(), Names, 1, Ids);
}

HRESULT
ScriptObject::BridgeNames(REFIID, LPOLESTR *Names, UINT Count, DISPID *Ids)
{
    return GetIDsOfNames(IID_NULL, Names, Count, 0, Ids);
}

HRESULT
ScriptObject::BridgeDispatch(void *Object, REFIID Iid, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                             EXCEPINFO *Exception, UINT *ArgError)
{
    const BridgeEntry *Entry = m_Typed.Owner(Id);

    HRESULT hr;

    if (Entry && !IsEqualIID(*Entry->Iid, Iid))
        return Invoke(Id, IID_NULL, 0, Flags, Params, Result, Exception, ArgError);
    hr = BridgeInvoke(Object, Iid, Id, Flags, Params, Result, Exception, ArgError);
    if (hr == DISP_E_MEMBERNOTFOUND && !Entry)
        hr = Invoke(Id, IID_NULL, 0, Flags, Params, Result, Exception, ArgError);
    return hr;
}

STDMETHODIMP
ScriptObject::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                     UINT *ArgError)
{
    return InvokeCaller(Id, Flags, Params, Result, Exception, ArgError, nullptr);
}

HRESULT
ScriptObject::InvokeCaller(DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                           UINT *ArgError, IServiceProvider *Caller)
{
    const BridgeEntry *Entry = m_Typed.Resolve(m_Interfaces, Id);

    if (Entry)
    {
        if (std::find(m_Interfaces.begin(), m_Interfaces.end(), std::string("!") + Entry->Name) != m_Interfaces.end() &&
            LegacyDispatchMode(m_Owner))
        {
            if (Exception)
                Exception->scode = E_NOINTERFACE;
            return E_NOINTERFACE;
        }
        BSTR Method = nullptr;

        if ((Flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) && !LegacyDispatchMode(m_Owner) &&
            BridgeMethodName(*Entry->Iid, Id, &Method))
        {
            DISPID Dynamic;
            HRESULT hr = m_Owner->DynamicId(Target(), WideToUtf8(Method), true, &Dynamic);

            SysFreeString(Method);
            return FAILED(hr) ? hr : m_Owner->DynamicInvoke(Target(), Dynamic, Flags, Params, Result);
        }
        IUnknown *Typed = m_Bridges.Find(Entry, this);

        if (!Typed)
            return E_OUTOFMEMORY;
        return BridgeInvoke(Typed, *Entry->Iid, Id, Flags, Params, Result, Exception, ArgError, Caller);
    }
    if (Id == DISPID_VALUE && (Flags & DISPATCH_CONSTRUCT))
    {
        WCHAR CreateName[] = L"create";
        LPOLESTR Names[1] = { CreateName };
        DISPID Create;

        if (FAILED(m_Typed.Lookup(m_Interfaces, Names, 1, &Create)) || !(Entry = m_Typed.Resolve(m_Interfaces, Create)))
            return DISP_E_MEMBERNOTFOUND;
        IUnknown *Typed = m_Bridges.Find(Entry, this);

        if (!Typed)
            return E_OUTOFMEMORY;
        return BridgeInvoke(Typed, *Entry->Iid, Create, DISPATCH_METHOD, Params, Result, Exception, ArgError, Caller);
    }
    if (Id == DISPID_VALUE && (Flags & DISPATCH_PROPERTYGET) && (!Params || !Params->cArgs))
    {
        ScriptValue Value;

        if (!Result)
            return S_OK;
        if (!m_Owner->Evaluate("__lntValue(" + Target() + ")", Value) || Value.Type != ScriptValue::Kind::String)
            return DISP_E_MEMBERNOTFOUND;
        V_VT(Result) = VT_BSTR;
        V_BSTR(Result) = ToBstr(Value.Text);
        return V_BSTR(Result) ? S_OK : E_OUTOFMEMORY;
    }
    return m_Owner->DynamicInvoke(Target(), Id, Flags, Params, Result);
}

STDMETHODIMP
ScriptObject::GetDispID(BSTR Name, DWORD Flags, DISPID *Id)
{
    if (!Name || !Id)
        return E_POINTER;
    HRESULT Typed = TypedElementId(m_Owner, m_Typed, m_Interfaces, Name, Flags, Id, Target());
    ScriptValue Hidden;

    if (Typed == S_OK && !(Flags & fdexNameEnsure) &&
        m_Owner->Evaluate("__lntHiddenName(" + Target() + ", " + Quote(WideToUtf8(Name)) + ")", Hidden) &&
        Hidden.Type == ScriptValue::Kind::Boolean && Hidden.Boolean)
    {
        *Id = DISPID_UNKNOWN;
        return DISP_E_UNKNOWNNAME;
    }
    if (Typed != S_FALSE)
        return Typed;
    PluginHost *Plugin = m_Owner->FindPlugin(m_Handle);
    if (Plugin)
    {
        HRESULT hr = Plugin->ControlIdOfName(Name, Id);

        Plugin->Release();
        if (SUCCEEDED(hr))
        {
            if (std::find(m_PluginIds.begin(), m_PluginIds.end(), *Id) == m_PluginIds.end())
                m_PluginIds.push_back(*Id);
            return S_OK;
        }
    }
    return m_Owner->DynamicId(Target(), WideToUtf8(Name), (Flags & fdexNameEnsure) != 0, Id);
}

STDMETHODIMP
ScriptObject::InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                       IServiceProvider *Caller)
{
    if (std::find(m_PluginIds.begin(), m_PluginIds.end(), Id) != m_PluginIds.end())
    {
        PluginHost *Plugin = m_Owner->FindPlugin(m_Handle);

        if (Plugin)
        {
            HRESULT hr = Plugin->InvokeControl(Id, Lcid, Flags, Params, Result, Exception);

            Plugin->Release();
            return hr;
        }
    }
    EXCEPINFO Local;
    HRESULT hr;

    if (Exception)
        return InvokeCaller(Id, Flags, Params, Result, Exception, nullptr, Caller);
    memset(&Local, 0, sizeof(Local));
    hr = InvokeCaller(Id, Flags, Params, Result, &Local, nullptr, Caller);
    if (hr == DISP_E_EXCEPTION && FAILED(Local.scode))
        hr = Local.scode;
    SysFreeString(Local.bstrSource);
    SysFreeString(Local.bstrDescription);
    SysFreeString(Local.bstrHelpFile);
    return hr;
}

static bool
LegacyDispatchMode(Document *Owner)
{
    ScriptValue Mode;

    return Owner->Evaluate("__lntDocumentMode()", Mode) && Mode.Type == ScriptValue::Kind::Number && Mode.Number < 9;
}

STDMETHODIMP
ScriptObject::DeleteMemberByName(BSTR Name, DWORD)
{
    DISPID Id;

    if (!Name)
        return E_POINTER;
    if (SUCCEEDED(m_Typed.Lookup(m_Interfaces, &Name, 1, &Id)))
        return S_FALSE;
    if (LegacyDispatchMode(m_Owner))
        return E_NOTIMPL;
    return m_Owner->DynamicDelete(Target(), WideToUtf8(Name));
}

STDMETHODIMP
ScriptObject::DeleteMemberByDispID(DISPID Id)
{
    ITypeInfo *Info = TypeInfo();
    HRESULT hr = ExDeleteByDispID(m_Owner, Info, Target(), Id);

    if (Info)
        Info->Release();
    return hr;
}

ITypeInfo *
ScriptObject::TypeInfo()
{
    ITypeInfo *Info = nullptr;

    if (FAILED(GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info)))
        return nullptr;
    return Info;
}

STDMETHODIMP
ScriptObject::GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties)
{
    ITypeInfo *Info = TypeInfo();
    HRESULT hr = ExMemberProperties(m_Owner, Info, Target(), Id, Fetch, Properties);

    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
ScriptObject::GetMemberName(DISPID Id, BSTR *Name)
{
    ITypeInfo *Info = TypeInfo();
    HRESULT hr = ExMemberName(m_Owner, Info, Id, Name);

    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
ScriptObject::GetNextDispID(DWORD, DISPID Id, DISPID *Next)
{
    ITypeInfo *Info = TypeInfo();
    HRESULT hr = ExNextDispID(m_Owner, Info, Target(), m_Builtins, m_Listed, Id, Next);

    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
ScriptObject::GetNameSpaceParent(IUnknown **Parent)
{
    if (!Parent)
        return E_POINTER;
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(IID_IUnknown, (void **)Parent);
}

HRESULT
ScriptObject::Bridge(const char *Interface, const char *Name, BridgeKind Kind, VARIANT *Args, UINT Count,
                     VARIANT *Result)
{
    if (!strcmp(Interface, "IHTMLLocation") && Count >= 1 && V_VT(&Args[0]) == VT_BSTR &&
        ((Kind == BridgeKind::Put && !strcmp(Name, "href")) || (Kind == BridgeKind::Call && !strcmp(Name, "replace"))))
    {
        HRESULT hr = m_Owner->HostNavigate(Target(), V_BSTR(&Args[0]), Kind == BridgeKind::Call);

        if (hr != S_FALSE)
        {
            VariantInit(Result);
            return hr;
        }
    }
    if (!strcmp(Interface, "IOmHistory") && Kind == BridgeKind::Get && !strcmp(Name, "length"))
    {
        DWORD Entries;

        if (m_Owner->TravelLogEntries(Entries))
        {
            V_VT(Result) = VT_I2;
            V_I2(Result) = (SHORT)Entries;
            return S_OK;
        }
    }
    if (!strcmp(Interface, "IHTMLLocation") && Kind == BridgeKind::Call && !strcmp(Name, "reload") &&
        m_Owner->IsMainLocation(Target()))
    {
        VariantInit(Result);
        return m_Owner->Refresh(0, nullptr, nullptr, false);
    }
    return m_Owner->BridgeCall(Target(), Interface, Name, Kind, Args, Count, Result);
}

STDMETHODIMP
ScriptObject::OwningDoc(IHTMLDocument2 **Document)
{
    if (!Document)
        return E_POINTER;
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(IID_IHTMLDocument2, (void **)Document);
}

std::string
ScriptObject::Target() const
{
    return "__lntDeref(" + NumberLiteral(m_Handle) + ")";
}

bool
ScriptObject::DispName(std::string &Name)
{
    ScriptValue Value;

    AcquireSRWLockShared(&m_DispNameLock);
    if (m_HaveDispName)
    {
        Name = m_DispName;
        ReleaseSRWLockShared(&m_DispNameLock);
        return true;
    }
    ReleaseSRWLockShared(&m_DispNameLock);
    if (!m_Owner->Evaluate("__lntDispName(" + Target() + ")", Value) || Value.Type != ScriptValue::Kind::String)
        return false;
    AcquireSRWLockExclusive(&m_DispNameLock);
    m_DispName = Value.Text;
    m_HaveDispName = true;
    ReleaseSRWLockExclusive(&m_DispNameLock);
    Name = Value.Text;
    return true;
}

bool
ScriptObject::Apply(const char *Function, ScriptValue &Value)
{
    return m_Owner->Evaluate(std::string(Function) + "(" + Target() + ")", Value);
}

ScriptEnum::ScriptEnum(Document *Owner, double Handle, ULONG Index) : m_Owner(Owner), m_Handle(Handle), m_Index(Index)
{
    m_Owner->AddRef();
}

ScriptEnum::~ScriptEnum()
{
    m_Owner->Release();
}

STDMETHODIMP
ScriptEnum::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IEnumVARIANT))
    {
        *Object = static_cast<IEnumVARIANT *>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG)
ScriptEnum::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

ULONG
ScriptEnum::Length()
{
    ScriptValue Value;

    if (!m_Owner->Evaluate("__lntDeref(" + NumberLiteral(m_Handle) + ").length", Value) ||
        Value.Type != ScriptValue::Kind::Number || Value.Number < 0)
    {
        return 0;
    }
    return (ULONG)Value.Number;
}

STDMETHODIMP
ScriptEnum::Next(ULONG Count, VARIANT *Items, ULONG *Fetched)
{
    ULONG Length = this->Length();
    ULONG Done = 0;
    HRESULT Status = S_OK;

    if (!Items)
        return E_INVALIDARG;
    while (Done < Count && m_Index < Length)
    {
        ScriptValue Value;

        if (!m_Owner->Evaluate("__lntDeref(" + NumberLiteral(m_Handle) + ")[" + std::to_string(m_Index) + "]", Value))
        {
            Status = E_FAIL;
            break;
        }
        Status = m_Owner->ToVariant(Value, &Items[Done]);
        if (FAILED(Status))
            break;
        Done++;
        m_Index++;
    }
    if (FAILED(Status))
    {
        for (ULONG Item = 0; Item < Done; Item++)
            VariantClear(&Items[Item]);
        Done = 0;
    }
    if (Fetched)
        *Fetched = Done;
    if (FAILED(Status))
        return Status;
    return Done == Count ? S_OK : S_FALSE;
}

STDMETHODIMP
ScriptEnum::Skip(ULONG Count)
{
    ULONG Length = this->Length();
    ULONG Left = m_Index < Length ? Length - m_Index : 0;

    m_Index += Count < Left ? Count : Left;
    return Count <= Left ? S_OK : S_FALSE;
}

STDMETHODIMP
ScriptEnum::Reset()
{
    m_Index = 0;
    return S_OK;
}

STDMETHODIMP
ScriptEnum::Clone(IEnumVARIANT **Copy)
{
    if (!Copy)
        return E_POINTER;
    *Copy = new (std::nothrow) ScriptEnum(m_Owner, m_Handle, m_Index);
    return *Copy ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
EventObject::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IHTMLEventObj))
        *Object = static_cast<IHTMLEventObj *>(this);
    if (!*Object)
    {
        Trace("event QI miss " + GuidText(Iid));
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
EventObject::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
    {
        VariantClear(&m_ReturnValue);
        delete this;
    }
    return Refs;
}

STDMETHODIMP
EventObject::GetTypeInfoCount(UINT *Count)
{
    if (!Count)
        return E_POINTER;
    *Count = 0;
    return S_OK;
}

STDMETHODIMP
EventObject::GetTypeInfo(UINT, LCID, ITypeInfo **Info)
{
    if (Info)
        *Info = nullptr;
    LNTWEB_TRACE_NOTIMPL();
    return E_NOTIMPL;
}

STDMETHODIMP
EventObject::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    static const struct
    {
        const WCHAR *Name;
        DISPID Id;
    } Members[] = {
        { L"type", DISPID_IHTMLEVENTOBJ_TYPE },
        { L"returnValue", DISPID_IHTMLEVENTOBJ_RETURNVALUE },
        { L"cancelBubble", DISPID_IHTMLEVENTOBJ_CANCELBUBBLE },
        { L"srcElement", DISPID_IHTMLEVENTOBJ_SRCELEMENT },
    };

    if (!Names || !Ids || !Count)
        return E_INVALIDARG;
    for (UINT Index = 0; Index < Count; Index++)
        Ids[Index] = DISPID_UNKNOWN;
    for (const auto &Member : Members)
    {
        if (!_wcsicmp(Names[0], Member.Name))
        {
            Ids[0] = Member.Id;
            return Count == 1 ? S_OK : DISP_E_UNKNOWNNAME;
        }
    }
    Trace("event unknown name " + WideToUtf8(Names[0]));
    return DISP_E_UNKNOWNNAME;
}

STDMETHODIMP
EventObject::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *, UINT *)
{
    VARIANT Converted;
    HRESULT hr;

    if (!Params)
        return E_INVALIDARG;
    if (Flags & DISPATCH_PROPERTYPUT)
    {
        if (Params->cArgs != 1)
            return DISP_E_BADPARAMCOUNT;
        switch (Id)
        {
            case DISPID_IHTMLEVENTOBJ_RETURNVALUE:
                return put_returnValue(Params->rgvarg[0]);
            case DISPID_IHTMLEVENTOBJ_CANCELBUBBLE:
                VariantInit(&Converted);
                hr = VariantChangeType(&Converted, &Params->rgvarg[0], 0, VT_BOOL);
                if (FAILED(hr))
                    return hr;
                return put_cancelBubble(V_BOOL(&Converted));
            default:
                return DISP_E_MEMBERNOTFOUND;
        }
    }
    if (!Result)
        return E_POINTER;
    VariantInit(Result);
    switch (Id)
    {
        case DISPID_IHTMLEVENTOBJ_TYPE:
            V_VT(Result) = VT_BSTR;
            return get_type(&V_BSTR(Result));
        case DISPID_IHTMLEVENTOBJ_RETURNVALUE:
            return get_returnValue(Result);
        case DISPID_IHTMLEVENTOBJ_CANCELBUBBLE:
            V_VT(Result) = VT_BOOL;
            return get_cancelBubble(&V_BOOL(Result));
        case DISPID_IHTMLEVENTOBJ_SRCELEMENT:
            V_VT(Result) = VT_NULL;
            return S_OK;
        default:
            Trace("event invoke miss " + std::to_string(Id));
            return DISP_E_MEMBERNOTFOUND;
    }
}

STDMETHODIMP
EventObject::get_srcElement(IHTMLElement **p)
{
    if (!p)
        return E_POINTER;
    *p = nullptr;
    return S_OK;
}

STDMETHODIMP
EventObject::put_returnValue(VARIANT v)
{
    return VariantCopy(&m_ReturnValue, &v);
}

STDMETHODIMP
EventObject::get_returnValue(VARIANT *p)
{
    if (!p)
        return E_POINTER;
    VariantInit(p);
    return VariantCopy(p, &m_ReturnValue);
}

STDMETHODIMP
EventObject::put_cancelBubble(VARIANT_BOOL v)
{
    m_CancelBubble = v != VARIANT_FALSE;
    return S_OK;
}

STDMETHODIMP
EventObject::get_cancelBubble(VARIANT_BOOL *p)
{
    if (!p)
        return E_POINTER;
    *p = m_CancelBubble ? VARIANT_TRUE : VARIANT_FALSE;
    return S_OK;
}

STDMETHODIMP
EventObject::get_type(BSTR *p)
{
    if (!p)
        return E_POINTER;
    *p = ToBstr(m_Type);
    return *p ? S_OK : E_OUTOFMEMORY;
}

bool
EventObject::Cancelled() const
{
    return V_VT(&m_ReturnValue) == VT_BOOL && V_BOOL(&m_ReturnValue) == VARIANT_FALSE;
}

HRESULT
EventObject::GetFalse(VARIANT_BOOL *p)
{
    if (!p)
        return E_POINTER;
    *p = VARIANT_FALSE;
    return S_OK;
}

HRESULT
EventObject::GetZero(LONG *p)
{
    if (!p)
        return E_POINTER;
    *p = 0;
    return S_OK;
}

static void
FireEvent(ConnectionPoint &Events, ConnectionPoint &Events2, DISPID Id, const char *Type)
{
    Events.Fire(Id, nullptr);
    EventObject *Event = new (std::nothrow) EventObject(Type);
    if (!Event)
        return;
    Events2.Fire(Id, static_cast<IHTMLEventObj *>(Event));
    Event->Release();
}

Window::Window(Document *Owner) : BridgeImplIHTMLWindow2(this), m_Owner(Owner)
{
}

Window::~Window()
{
    if (m_Location)
    {
        LocationProxy *Location = m_Location;

        m_Location = nullptr;
        Location->Detach();
        Location->Release();
    }
    if (m_Detached)
        m_Detached->Release();
    if (m_ScriptSite)
    {
        m_ScriptSite->Detach();
        m_ScriptSite->Release();
    }
    if (m_Owner)
        m_Owner->WindowGone();
}

STDMETHODIMP
Window::get_location(IHTMLLocation **Value)
{
    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!m_Location)
    {
        m_Location = new (std::nothrow) LocationProxy(this);
        if (!m_Location)
            return E_OUTOFMEMORY;
    }
    m_Location->AddRef();
    *Value = m_Location;
    return S_OK;
}

HRESULT
Window::QueryScriptSite(REFIID Iid, void **Object)
{
    if (!m_ScriptSite)
    {
        m_ScriptSite = new (std::nothrow) ScriptSite(this);
        if (!m_ScriptSite)
            return E_OUTOFMEMORY;
    }
    return static_cast<IActiveScriptSite *>(m_ScriptSite)->QueryInterface(Iid, Object);
}

void
Window::ResetScriptSite()
{
    if (!m_ScriptSite)
        return;
    m_ScriptSite->Detach();
    m_ScriptSite->Release();
    m_ScriptSite = nullptr;
}

class WindowIdentity final : public IObjectIdentity
{
public:
    explicit WindowIdentity(IHTMLWindow2 *Window) : m_Window(Window) { m_Window->AddRef(); }

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (!IsEqualIID(Iid, IID_IObjectIdentity))
            return m_Window->QueryInterface(Iid, Object);
        *Object = static_cast<IObjectIdentity *>(this);
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
        {
            m_Window->Release();
            delete this;
        }
        return Refs;
    }
    STDMETHODIMP IsEqualObject(IUnknown *Other) override
    {
        IServiceProvider *Provider = nullptr;
        HRESULT hr;

        if (!Other)
            return E_POINTER;
        hr = Other->QueryInterface(IID_IServiceProvider, (void **)&Provider);
        if (FAILED(hr))
            return hr;
        Provider->Release();
        return SameObject(Other, m_Window) ? S_OK : S_FALSE;
    }

private:
    LONG m_Refs = 1;
    IHTMLWindow2 *m_Window;
};

static HRESULT
FrameElementOf(IHTMLWindow2 *Parent, IUnknown *Child, VARIANT *Result)
{
    IHTMLDocument2 *Document = nullptr;
    IDocumentSelector *Selector = nullptr;
    IHTMLDOMChildrenCollection *List = nullptr;
    IDispatch *Element = nullptr;
    LONG Length = 0, Found = -1;
    BSTR Query = nullptr;
    HRESULT hr;

    V_VT(Result) = VT_DISPATCH;
    V_DISPATCH(Result) = nullptr;
    if (FAILED(Parent->get_length(&Length)))
        return S_OK;
    for (LONG Index = 0; Found < 0 && Index < Length; Index++)
    {
        VARIANT In, Out;

        V_VT(&In) = VT_I4;
        V_I4(&In) = Index;
        VariantInit(&Out);
        if (SUCCEEDED(Parent->item(&In, &Out)) && V_VT(&Out) == VT_DISPATCH && V_DISPATCH(&Out) &&
            SameObject(V_DISPATCH(&Out), Child))
        {
            Found = Index;
        }
        VariantClear(&Out);
    }
    if (Found < 0)
        return S_OK;
    hr = Parent->get_document(&Document);
    if (SUCCEEDED(hr) && !Document)
        hr = E_FAIL;
    if (SUCCEEDED(hr))
        hr = Document->QueryInterface(IID_IDocumentSelector, (void **)&Selector);
    if (SUCCEEDED(hr))
    {
        Query = SysAllocString(L"iframe,frame");
        hr = Query ? Selector->querySelectorAll(Query, &List) : E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr) && !List)
        hr = E_FAIL;
    if (SUCCEEDED(hr))
        hr = List->item(Found, &Element);
    SysFreeString(Query);
    if (List)
        List->Release();
    if (Selector)
        Selector->Release();
    if (Document)
        Document->Release();
    if (FAILED(hr))
        return hr;
    V_DISPATCH(Result) = Element;
    return S_OK;
}

STDMETHODIMP
Window::QueryInterface(REFIID Iid, void **Object)
{
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IHTMLWindow2) ||
        IsEqualIID(Iid, IID_IHTMLFramesCollection2))
    {
        *Object = static_cast<IHTMLWindow2 *>(this);
    }
    else if (IsEqualIID(Iid, IID_IConnectionPointContainer))
    {
        *Object = static_cast<IConnectionPointContainer *>(this);
    }
    else if (IsEqualIID(Iid, IID_IHTMLPrivateWindow))
    {
        *Object = static_cast<IHTMLPrivateWindow *>(this);
    }
    else if (IsEqualIID(Iid, DIID_DispHTMLWindow2))
    {
        *Object = static_cast<IHTMLWindow2 *>(this);
    }
    else if (IsEqualIID(Iid, IID_IDispatchEx))
    {
        *Object = static_cast<IDispatchEx *>(&m_DispatchEx);
    }
    else if (IsEqualIID(Iid, IID_IObjectIdentity))
    {
        WindowIdentity *Identity = new (std::nothrow) WindowIdentity(static_cast<IHTMLWindow2 *>(this));

        if (!Identity)
            return E_OUTOFMEMORY;
        *Object = static_cast<IObjectIdentity *>(Identity);
        return S_OK;
    }
    else if (IsEqualIID(Iid, IID_IServiceProvider))
    {
        *Object = static_cast<IServiceProvider *>(&m_Services);
    }
    else if (!IsEqualIID(Iid, IID_IHTMLWindow2))
    {
        *Object = m_Bridges.Find(Iid, this, WindowBridges);
    }
    if (!*Object)
    {
        Trace("window QI miss " + GuidText(Iid));
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP
Window::EnumConnectionPoints(IEnumConnectionPoints **Points)
{
    Trace("window EnumConnectionPoints");
    if (!Points)
        return E_POINTER;
    *Points = new (std::nothrow) lntweb::EnumConnectionPoints({ &m_EventsPoint, &m_Events2Point });
    return *Points ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
Window::FindConnectionPoint(REFIID Iid, IConnectionPoint **Point)
{
    if (!Point)
        return E_POINTER;
    *Point = nullptr;
    for (ConnectionPoint *Candidate : { &m_EventsPoint, &m_Events2Point })
    {
        if (IsEqualIID(Iid, Candidate->Iid()))
        {
            Trace("window FindConnectionPoint " + GuidText(Iid));
            *Point = Candidate;
            AddRef();
            return S_OK;
        }
    }
    Trace("window FindConnectionPoint miss " + GuidText(Iid));
    return CONNECT_E_NOCONNECTION;
}

STDMETHODIMP
Window::SuperNavigate(BSTR Url, BSTR, BSTR, BSTR, VARIANT *PostData, VARIANT *Headers, ULONG Flags)
{
    if (!m_Owner)
        return E_FAIL;
    return m_Owner->SuperNavigate(Url, PostData, Headers, Flags);
}

STDMETHODIMP
Window::GetAddressBarUrl(BSTR *Url)
{
    if (!Url)
        return E_INVALIDARG;
    *Url = SysAllocString(m_Owner ? Utf8ToWide(m_Owner->CurrentUrl()).c_str() : L"about:blank");
    return *Url ? S_OK : E_OUTOFMEMORY;
}

void
Window::FireLoad()
{
    AddRef();
    FireEvent(m_EventsPoint, m_Events2Point, DISPID_HTMLWINDOWEVENTS2_ONLOAD, "load");
    Release();
}

void
Window::FireError(const std::string &Message, const std::wstring &Url, int Line)
{
    VARIANT Args[3];
    DISPPARAMS Params = { Args, nullptr, 3, 0 };

    V_VT(&Args[0]) = VT_I4;
    V_I4(&Args[0]) = Line;
    V_VT(&Args[1]) = VT_BSTR;
    V_BSTR(&Args[1]) = Url.empty() ? nullptr : SysAllocString(Url.c_str());
    V_VT(&Args[2]) = VT_BSTR;
    V_BSTR(&Args[2]) = SysAllocString(Utf8ToWide(Message).c_str());
    AddRef();
    m_EventsPoint.FireParams(DISPID_HTMLWINDOWEVENTS_ONERROR, &Params);
    m_Events2Point.FireParams(DISPID_HTMLWINDOWEVENTS2_ONERROR, &Params);
    Release();
    SysFreeString(V_BSTR(&Args[1]));
    SysFreeString(V_BSTR(&Args[2]));
}

STDMETHODIMP_(ULONG)
Window::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
Window::GetTypeInfoCount(UINT *Count)
{
    return BridgeTypeInfoCount(Count);
}

STDMETHODIMP
Window::GetTypeInfo(UINT Index, LCID, ITypeInfo **Info)
{
    return BridgeTypeInfo(DIID_DispHTMLWindow2, Index, Info);
}

STDMETHODIMP
Window::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    if (SUCCEEDED(m_Typed.Lookup(WindowBridges, Names, Count, Ids)))
        return S_OK;
    if (!m_Owner)
        return E_ACCESSDENIED;
    return m_Owner->DynamicIds("globalThis", Names, Count, Ids);
}

STDMETHODIMP
Window::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
               UINT *ArgError)
{
    return InvokeCaller(Id, Flags, Params, Result, Exception, ArgError, nullptr);
}

static HRESULT
PostMessageSource(IServiceProvider *Caller, bool Legacy, IHTMLWindow2 **Source)
{
    IOleCommandTarget *Target = nullptr, *ParentTarget = nullptr;
    IServiceProvider *Parent = nullptr;
    VARIANT Window;
    HRESULT hr;

    *Source = nullptr;
    if (!Caller)
        return E_FAIL;
    if (Caller->QueryService(IID_IActiveScriptSite, IID_IOleCommandTarget, (void **)&Target) != S_OK)
        Target = nullptr;
    if (Legacy && Caller->QueryService(SID_GetCaller, IID_IServiceProvider, (void **)&Parent) == S_OK && Parent)
    {
        hr = Parent->QueryService(IID_IActiveScriptSite, IID_IOleCommandTarget, (void **)&ParentTarget);
        Parent->Release();
        if (hr == S_OK && ParentTarget)
        {
            if (Target)
                Target->Release();
            Target = ParentTarget;
        }
    }
    if (!Target)
        return E_FAIL;
    VariantInit(&Window);
    hr = Target->Exec(&CGID_ScriptSite, CMDID_SCRIPTSITE_SECURITY_WINDOW, 0, nullptr, &Window);
    Target->Release();
    if (hr != S_OK)
        return hr;
    if (!V_DISPATCH(&Window))
        return E_FAIL;
    hr = V_DISPATCH(&Window)->QueryInterface(IID_IHTMLWindow2, (void **)Source);
    V_DISPATCH(&Window)->Release();
    return hr;
}

static BSTR
WindowOrigin(IHTMLWindow2 *Window)
{
    IHTMLLocation *Location = nullptr;
    BSTR Protocol = nullptr, Host = nullptr, Origin;
    std::wstring Text;

    if (SUCCEEDED(Window->get_location(&Location)) && Location)
    {
        Location->get_protocol(&Protocol);
        Location->get_host(&Host);
        Location->Release();
    }
    if (Protocol)
        Text = Protocol;
    if (Host && *Host)
        Text += std::wstring(L"//") + Host;
    SysFreeString(Protocol);
    SysFreeString(Host);
    Origin = SysAllocString(Text.c_str());
    return Origin;
}

HRESULT
Window::PostMessageCaller(DISPPARAMS *Params, VARIANT *Result, IServiceProvider *Caller)
{
    bool Legacy;
    IHTMLWindow2 *Source = nullptr;
    VARIANT Args[4], Ignored;
    HRESULT hr;

    assert(Params && Params->cArgs >= 2);
    if (!m_Owner)
        return E_ACCESSDENIED;
    if (V_VT(&Params->rgvarg[Params->cArgs - 2]) != VT_BSTR)
        return E_INVALIDARG;
    Legacy = LegacyDispatchMode(m_Owner);
    if (PostMessageSource(Caller, Legacy, &Source) != S_OK || !Source)
    {
        if (Legacy)
            return E_ABORT;
        Source = static_cast<IHTMLWindow2 *>(this);
        Source->AddRef();
    }
    Args[0] = Params->rgvarg[Params->cArgs - 1];
    Args[1] = Params->rgvarg[Params->cArgs - 2];
    V_VT(&Args[2]) = VT_DISPATCH;
    V_DISPATCH(&Args[2]) = Source;
    V_VT(&Args[3]) = VT_BSTR;
    V_BSTR(&Args[3]) = WindowOrigin(Source);
    if (!V_BSTR(&Args[3]))
    {
        Source->Release();
        return E_OUTOFMEMORY;
    }
    VariantInit(&Ignored);
    hr = m_Owner->BridgeCall("globalThis", "IHTMLWindow6", "postMessage", BridgeKind::Call, Args, 4,
                             Result ? Result : &Ignored);
    VariantClear(&Ignored);
    SysFreeString(V_BSTR(&Args[3]));
    Source->Release();
    return hr;
}

HRESULT
Window::InvokeCaller(DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception, UINT *ArgError,
                     IServiceProvider *Caller)
{
    if (Id == DISPID_IHTMLWINDOW2_SETTIMEOUT || Id == DISPID_IHTMLWINDOW2_SETINTERVAL)
        return DISP_E_MEMBERNOTFOUND;
    if (Id == DISPID_IHTMLWINDOW6_POSTMESSAGE && (Flags & DISPATCH_METHOD) && Params && Params->cArgs >= 2 &&
        !Params->cNamedArgs)
    {
        HRESULT hr = PostMessageCaller(Params, Result, Caller);

        if (FAILED(hr) && Exception)
        {
            Exception->scode = hr;
            return DISP_E_EXCEPTION;
        }
        return hr;
    }
    if ((Id == DISPID_IHTMLWINDOW2_OPTION || Id == DISPID_IHTMLWINDOW2_IMAGE) && Flags == DISPATCH_PROPERTYGET &&
        (!Params || !Params->cArgs))
    {
        ScriptValue Factory;

        if (!m_Owner)
            return E_ACCESSDENIED;
        if (!m_Owner->Evaluate(Id == DISPID_IHTMLWINDOW2_OPTION ? "__lntFactory(\"Option\")" : "__lntFactory(\"Image\")",
                               Factory) ||
            Factory.Type != ScriptValue::Kind::Object)
            return E_FAIL;
        return Result ? m_Owner->ToVariant(Factory, Result) : S_OK;
    }

    const BridgeEntry *Entry = m_Typed.Resolve(WindowBridges, Id);

    if (Entry)
    {
        IUnknown *Typed = IsEqualIID(*Entry->Iid, IID_IHTMLWindow2) ? static_cast<IHTMLWindow2 *>(this)
                                                                     : m_Bridges.Find(Entry, this);

        if (!Typed)
            return E_OUTOFMEMORY;
        return BridgeInvoke(Typed, *Entry->Iid, Id, Flags, Params, Result, Exception, ArgError, Caller);
    }
    if (!m_Owner)
        return E_ACCESSDENIED;
    return m_Owner->DynamicInvoke("globalThis", Id, Flags, Params, Result);
}

STDMETHODIMP
WindowServices::QueryInterface(REFIID Iid, void **Object)
{
    return static_cast<IHTMLWindow2 *>(m_Owner)->QueryInterface(Iid, Object);
}

STDMETHODIMP_(ULONG)
WindowServices::AddRef()
{
    return static_cast<IHTMLWindow2 *>(m_Owner)->AddRef();
}

STDMETHODIMP_(ULONG)
WindowServices::Release()
{
    return static_cast<IHTMLWindow2 *>(m_Owner)->Release();
}

STDMETHODIMP
WindowServices::QueryService(REFGUID Service, REFIID Iid, void **Object)
{
    return m_Owner->QueryService(Service, Iid, Object);
}

HRESULT
Window::QueryService(REFGUID Service, REFIID Iid, void **Object)
{
    IServiceProvider *Services = nullptr;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualGUID(Service, IID_IHTMLWindow2))
        return static_cast<IHTMLWindow2 *>(this)->QueryInterface(Iid, Object);
    if (!m_Owner || FAILED(static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(IID_IServiceProvider, (void **)&Services)))
        return E_NOINTERFACE;
    hr = Services->QueryService(Service, Iid, Object);
    Services->Release();
    return hr;
}

STDMETHODIMP
WindowDispatchEx::QueryInterface(REFIID Iid, void **Object)
{
    return static_cast<IHTMLWindow2 *>(m_Owner)->QueryInterface(Iid, Object);
}

STDMETHODIMP_(ULONG)
WindowDispatchEx::AddRef()
{
    return static_cast<IHTMLWindow2 *>(m_Owner)->AddRef();
}

STDMETHODIMP_(ULONG)
WindowDispatchEx::Release()
{
    return static_cast<IHTMLWindow2 *>(m_Owner)->Release();
}

STDMETHODIMP
WindowDispatchEx::GetTypeInfoCount(UINT *Count)
{
    return m_Owner->GetTypeInfoCount(Count);
}

STDMETHODIMP
WindowDispatchEx::GetTypeInfo(UINT Index, LCID Lcid, ITypeInfo **Info)
{
    return m_Owner->GetTypeInfo(Index, Lcid, Info);
}

STDMETHODIMP
WindowDispatchEx::GetIDsOfNames(REFIID Iid, LPOLESTR *Names, UINT Count, LCID Lcid, DISPID *Ids)
{
    return m_Owner->GetIDsOfNames(Iid, Names, Count, Lcid, Ids);
}

STDMETHODIMP
WindowDispatchEx::Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                         EXCEPINFO *Exception, UINT *ArgError)
{
    return m_Owner->Invoke(Id, Iid, Lcid, Flags, Params, Result, Exception, ArgError);
}

STDMETHODIMP
WindowDispatchEx::GetDispID(BSTR Name, DWORD Flags, DISPID *Id)
{
    HRESULT hr;

    if (!Name || !Id)
        return E_POINTER;
    for (size_t Index = 0; Index < m_Foreign.size(); ++Index)
    {
        if (m_Foreign[Index].Name == Name)
        {
            *Id = LNTWEB_DISPID_FOREIGN + (DISPID)Index;
            return S_OK;
        }
    }
    if (m_Owner->Owner())
    {
        ULONG Engine;
        DISPID Foreign;

        if (SUCCEEDED(m_Owner->Owner()->ForeignGlobal(Name, Flags, &Engine, &Foreign)))
        {
            hr = m_Owner->GetIDsOfNames(IID_NULL, &Name, 1, LOCALE_SYSTEM_DEFAULT, Id);
            if (SUCCEEDED(hr) && *Id < LNTWEB_DISPID_BASE)
                return hr;
            m_Foreign.push_back({ Name, Engine, Foreign });
            *Id = LNTWEB_DISPID_FOREIGN + (DISPID)(m_Foreign.size() - 1);
            return S_OK;
        }
    }
    hr = m_Owner->GetIDsOfNames(IID_NULL, &Name, 1, LOCALE_SYSTEM_DEFAULT, Id);
    if (hr == DISP_E_UNKNOWNNAME && (Flags & fdexNameCaseInsensitive) && m_Owner->Owner())
    {
        ScriptValue Found;

        if (m_Owner->Owner()->Evaluate("__lntFoldName(globalThis, " + Quote(WideToUtf8(Name)) + ")", Found) &&
            Found.Type == ScriptValue::Kind::String)
        {
            std::wstring Real = Utf8ToWide(Found.Text);
            LPOLESTR RealName = const_cast<LPOLESTR>(Real.c_str());

            hr = m_Owner->GetIDsOfNames(IID_NULL, &RealName, 1, LOCALE_SYSTEM_DEFAULT, Id);
        }
    }
    if (hr == DISP_E_UNKNOWNNAME && (Flags & fdexNameEnsure) && m_Owner->Owner())
        hr = m_Owner->Owner()->DynamicId("globalThis", WideToUtf8(Name), true, Id);
    return hr;
}

STDMETHODIMP
WindowDispatchEx::DeleteMemberByName(BSTR Name, DWORD)
{
    DISPID Id;

    if (!Name)
        return E_POINTER;
    if (!m_Owner->Owner())
        return E_ACCESSDENIED;
    if (SUCCEEDED(m_Owner->GetIDsOfNames(IID_NULL, &Name, 1, LOCALE_SYSTEM_DEFAULT, &Id)) && Id < LNTWEB_DISPID_BASE)
        return S_FALSE;
    if (LegacyDispatchMode(m_Owner->Owner()))
        return E_NOTIMPL;
    return m_Owner->Owner()->DynamicDelete("globalThis", WideToUtf8(Name));
}

STDMETHODIMP
WindowDispatchEx::DeleteMemberByDispID(DISPID Id)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    if (!m_Owner->Owner())
        return E_ACCESSDENIED;
    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExDeleteByDispID(m_Owner->Owner(), Info, "globalThis", Id);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
WindowDispatchEx::GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    if (!m_Owner->Owner())
        return E_ACCESSDENIED;
    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExMemberProperties(m_Owner->Owner(), Info, "globalThis", Id, Fetch, Properties);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
WindowDispatchEx::GetMemberName(DISPID Id, BSTR *Name)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    if (!m_Owner->Owner())
        return E_ACCESSDENIED;
    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExMemberName(m_Owner->Owner(), Info, Id, Name);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
WindowDispatchEx::GetNextDispID(DWORD, DISPID Id, DISPID *Next)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    if (!m_Owner->Owner())
        return E_ACCESSDENIED;
    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExNextDispID(m_Owner->Owner(), Info, "globalThis", m_Builtins, m_Listed, Id, Next);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
WindowDispatchEx::GetNameSpaceParent(IUnknown **Parent)
{
    if (!Parent)
        return E_POINTER;
    *Parent = nullptr;
    return S_OK;
}

STDMETHODIMP
WindowDispatchEx::InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                           IServiceProvider *Caller)
{
    if (Id >= LNTWEB_DISPID_FOREIGN && (size_t)(Id - LNTWEB_DISPID_FOREIGN) < m_Foreign.size())
    {
        const ForeignName &Entry = m_Foreign[Id - LNTWEB_DISPID_FOREIGN];

        if (!m_Owner->Owner())
            return E_ACCESSDENIED;
        return m_Owner->Owner()->ForeignInvoke(Entry.Engine, Entry.Id, Lcid, Flags, Params, Result, Exception, Caller);
    }
    return m_Owner->InvokeCaller(Id, Flags, Params, Result, Exception, nullptr, Caller);
}

HRESULT
Window::Bridge(const char *Interface, const char *Name, BridgeKind Kind, VARIANT *Args, UINT Count, VARIANT *Result)
{
    if (!m_Owner)
        return E_ACCESSDENIED;
    if (!strcmp(Interface, "IHTMLWindow2") && Kind == BridgeKind::Call && !strcmp(Name, "open") && Count >= 1 &&
        V_VT(&Args[0]) == VT_BSTR && V_BSTR(&Args[0]))
    {
        std::wstring Url = V_BSTR(&Args[0]);
        BSTR Original = V_BSTR(&Args[0]), Translated;
        HRESULT hr;

        m_Owner->TranslateHostUrl(Url);
        Translated = SysAllocString(Url.c_str());
        if (!Translated)
            return E_OUTOFMEMORY;
        V_BSTR(&Args[0]) = Translated;
        hr = m_Owner->BridgeCall("globalThis", Interface, Name, Kind, Args, Count, Result);
        V_BSTR(&Args[0]) = Original;
        SysFreeString(Translated);
        return hr;
    }
    if (!strcmp(Interface, "IHTMLWindow4") && !strcmp(Name, "frameElement") && Kind == BridgeKind::Get && m_Owner->FrameParent())
        return FrameElementOf(m_Owner->FrameParent(), static_cast<IHTMLWindow2 *>(this), Result);
    return m_Owner->BridgeCall("globalThis", Interface, Name, Kind, Args, Count, Result);
}

STDMETHODIMP
Window::get_parent(IHTMLWindow2 **Value)
{
    IHTMLWindow2 *Parent = m_Owner ? m_Owner->FrameParent() : nullptr;

    if (!m_Owner)
    {
        if (!Value)
            return E_POINTER;
        AddRef();
        *Value = static_cast<IHTMLWindow2 *>(this);
        return S_OK;
    }
    if (!Parent)
        return BridgeImplIHTMLWindow2::get_parent(Value);
    if (!Value)
        return E_POINTER;
    Parent->AddRef();
    *Value = Parent;
    return S_OK;
}

STDMETHODIMP
Window::focus()
{
    HWND View = m_Owner ? m_Owner->View() : nullptr;

    if (View && GetWindowThreadProcessId(View, nullptr) == GetCurrentThreadId() && !IsChild(View, GetFocus()))
        SetFocus(View);
    return BridgeImplIHTMLWindow2::focus();
}

STDMETHODIMP
Window::get_top(IHTMLWindow2 **Value)
{
    IHTMLWindow2 *Parent = m_Owner ? m_Owner->FrameParent() : nullptr;

    if (!Parent)
        return BridgeImplIHTMLWindow2::get_top(Value);
    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    return Parent->get_top(Value);
}

STDMETHODIMP
Window::get_document(IHTMLDocument2 **Value)
{
    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (m_Owner)
        return m_Owner->GetNode(Value);
    if (!m_Detached)
    {
        DocumentNode *Node = new (std::nothrow) DocumentNode();

        if (!Node)
            return E_OUTOFMEMORY;
        m_Detached = static_cast<IHTMLDocument2 *>(Node);
    }
    m_Detached->AddRef();
    *Value = m_Detached;
    return S_OK;
}

STDMETHODIMP
ScriptSite::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IActiveScriptSite))
        *Object = static_cast<IActiveScriptSite *>(this);
    else if (IsEqualIID(Iid, IID_IOleCommandTarget))
        *Object = static_cast<IOleCommandTarget *>(this);
    else
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
ScriptSite::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
ScriptSite::GetLCID(LCID *Lcid)
{
    if (!Lcid)
        return E_POINTER;
    *Lcid = GetUserDefaultLCID();
    return S_OK;
}

STDMETHODIMP
ScriptSite::GetItemInfo(LPCOLESTR Name, DWORD Mask, IUnknown **Item, ITypeInfo **Info)
{
    HRESULT hr;

    if (!Name || !(Mask & (SCRIPTINFO_IUNKNOWN | SCRIPTINFO_ITYPEINFO)) ||
        (Mask & ~(SCRIPTINFO_IUNKNOWN | SCRIPTINFO_ITYPEINFO)) || ((Mask & SCRIPTINFO_IUNKNOWN) && !Item) ||
        ((Mask & SCRIPTINFO_ITYPEINFO) && !Info))
    {
        return E_INVALIDARG;
    }
    if (Item)
        *Item = nullptr;
    if (Info)
        *Info = nullptr;
    if (wcscmp(Name, L"window"))
        return TYPE_E_ELEMENTNOTFOUND;
    if (!m_Owner)
        return E_FAIL;
    if (Mask & SCRIPTINFO_ITYPEINFO)
    {
        hr = static_cast<IHTMLWindow2 *>(m_Owner)->GetTypeInfo(0, LOCALE_USER_DEFAULT, Info);
        if (FAILED(hr))
            return hr;
    }
    if (Mask & SCRIPTINFO_IUNKNOWN)
    {
        *Item = static_cast<IHTMLWindow2 *>(m_Owner);
        (*Item)->AddRef();
    }
    return S_OK;
}

STDMETHODIMP
ScriptSite::GetDocVersionString(BSTR *)
{
    LNTWEB_TRACE_NOTIMPL();
    return E_NOTIMPL;
}

STDMETHODIMP
ScriptSite::OnScriptTerminate(const VARIANT *, const EXCEPINFO *)
{
    LNTWEB_TRACE_NOTIMPL();
    return E_NOTIMPL;
}

STDMETHODIMP
ScriptSite::OnStateChange(SCRIPTSTATE)
{
    return S_OK;
}

STDMETHODIMP
ScriptSite::OnScriptError(IActiveScriptError *)
{
    LNTWEB_TRACE_NOTIMPL();
    return E_NOTIMPL;
}

STDMETHODIMP
ScriptSite::QueryStatus(const GUID *, ULONG, OLECMD *, OLECMDTEXT *)
{
    LNTWEB_TRACE_NOTIMPL();
    return E_NOTIMPL;
}

STDMETHODIMP
ScriptSite::Exec(const GUID *Group, DWORD Id, DWORD, VARIANT *, VARIANT *Out)
{
    if (!Group || !IsEqualGUID(*Group, CGID_ScriptSite))
        return OLECMDERR_E_UNKNOWNGROUP;
    if (Id != CMDID_SCRIPTSITE_SECURITY_WINDOW)
        return OLECMDERR_E_NOTSUPPORTED;
    if (!Out)
        return E_POINTER;
    if (!m_Owner)
        return E_FAIL;
    V_VT(Out) = VT_DISPATCH;
    V_DISPATCH(Out) = static_cast<IHTMLWindow2 *>(m_Owner);
    V_DISPATCH(Out)->AddRef();
    return S_OK;
}

STDMETHODIMP
NodeServices::QueryInterface(REFIID Iid, void **Object)
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(Iid, Object);
}

STDMETHODIMP_(ULONG)
NodeServices::AddRef()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

STDMETHODIMP_(ULONG)
NodeServices::Release()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

STDMETHODIMP
NodeServices::QueryService(REFGUID Service, REFIID Iid, void **Object)
{
    return m_Owner->QueryService(Service, Iid, Object);
}

struct DelegateEntry
{
    const IID *Iid;
    BridgeBase *(*Create)(DelegateOwner *Owner);
};

#define LNTWEB_DELEGATE_ENTRY(Name)                                                                                \
    { &__uuidof(Name), [](DelegateOwner *Owner) -> BridgeBase * {                                                  \
          return new (std::nothrow) Delegate##Name(Owner);                                                         \
      } },

static const DelegateEntry Delegates[] = { LNTWEB_DELEGATES(LNTWEB_DELEGATE_ENTRY) };

class NodeDispatchEx : public DelegateIDispatchEx
{
public:
    explicit NodeDispatchEx(DelegateOwner *Owner) : DelegateIDispatchEx(Owner) {}

    STDMETHODIMP DeleteMemberByDispID(DISPID) override { return E_NOTIMPL; }
};

DocumentNode::DocumentNode(Document *Owner)
    : DelegateImplIHTMLDocument2(this), DelegateImplIHTMLDocument3(this), m_Owner(Owner)
{
    assert(Owner);
}

DocumentNode::DocumentNode()
    : DelegateImplIHTMLDocument2(this), DelegateImplIHTMLDocument3(this), m_Owner(nullptr)
{
}

DocumentNode::~DocumentNode()
{
    assert(!m_Refs);
    for (auto &Item : m_Delegates)
        delete Item.second;
    if (m_Owner)
        m_Owner->NodeGone();
    if (m_Window)
        m_Window->Release();
}

void
DocumentNode::Detach()
{
    if (m_Owner && !m_Window && FAILED(m_Owner->get_parentWindow(&m_Window)))
        m_Window = nullptr;
    m_Owner = nullptr;
}

STDMETHODIMP
DocumentNode::get_parentWindow(IHTMLWindow2 **Value)
{
    if (m_Owner)
        return DelegateImplIHTMLDocument2::get_parentWindow(Value);
    if (!Value)
        return E_POINTER;
    *Value = m_Window;
    if (!m_Window)
        return E_ACCESSDENIED;
    m_Window->AddRef();
    return S_OK;
}

STDMETHODIMP
DocumentNode::QueryInterface(REFIID Iid, void **Object)
{
    const DelegateEntry *Entry = nullptr;
    const IID *Mapped = &Iid;
    IUnknown *Target = nullptr;
    BridgeBase *Found = nullptr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IHTMLDocument) ||
        IsEqualIID(Iid, IID_IHTMLDocument2) || IsEqualIID(Iid, DIID_DispHTMLDocument))
    {
        *Object = static_cast<IHTMLDocument2 *>(this);
        AddRef();
        return S_OK;
    }
    if (IsEqualIID(Iid, IID_IHTMLDocument3))
    {
        *Object = static_cast<IHTMLDocument3 *>(this);
        AddRef();
        return S_OK;
    }
    if (IsEqualIID(Iid, IID_IServiceProvider))
    {
        *Object = static_cast<IServiceProvider *>(&m_Services);
        AddRef();
        return S_OK;
    }
    if (IsEqualIID(Iid, IID_IOleWindow) || IsEqualIID(Iid, IID_IOleInPlaceObject))
        Mapped = &IID_IOleInPlaceObjectWindowless;
    else if (IsEqualIID(Iid, IID_IPersist))
        Mapped = &IID_IPersistStreamInit;
    else if (IsEqualIID(Iid, IID_IProvideClassInfo) || IsEqualIID(Iid, IID_IProvideClassInfo2))
        Mapped = &IID_IProvideMultipleClassInfo;
    else if (IsEqualIID(Iid, IID_IParseDisplayName))
        Mapped = &IID_IOleContainer;
    for (const DelegateEntry &Candidate : Delegates)
    {
        if (IsEqualIID(*Candidate.Iid, *Mapped))
        {
            Entry = &Candidate;
            break;
        }
    }
    if (!Entry || FAILED(DelegateTarget(*Mapped, (void **)&Target)))
    {
        Trace("document node QI miss " + GuidText(Iid));
        return E_NOINTERFACE;
    }
    Target->Release();
    AcquireSRWLockExclusive(&m_Lock);
    auto It = m_Delegates.find(Entry->Iid);
    if (It != m_Delegates.end())
    {
        Found = It->second;
    }
    else
    {
        Found = IsEqualIID(*Entry->Iid, IID_IDispatchEx) ? new (std::nothrow) NodeDispatchEx(this) : Entry->Create(this);
        if (Found)
            m_Delegates[Entry->Iid] = Found;
    }
    ReleaseSRWLockExclusive(&m_Lock);
    if (!Found)
        return E_OUTOFMEMORY;
    *Object = Found->Unknown();
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
DocumentNode::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
DocumentNode::Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                     EXCEPINFO *Exception, UINT *ArgError)
{
    if (!m_Owner && Id == DISPID_READYSTATE && (Flags & DISPATCH_PROPERTYGET))
    {
        if (!Result)
            return E_POINTER;
        V_VT(Result) = VT_I4;
        V_I4(Result) = READYSTATE_UNINITIALIZED;
        return S_OK;
    }
    return DelegateImplIHTMLDocument2::Invoke(Id, Iid, Lcid, Flags, Params, Result, Exception, ArgError);
}

STDMETHODIMP
DocumentNode::get_readyState(BSTR *Value)
{
    if (!Value)
        return E_POINTER;
    if (m_Owner)
        return DelegateImplIHTMLDocument2::get_readyState(Value);
    *Value = SysAllocString(L"uninitialized");
    return *Value ? S_OK : E_OUTOFMEMORY;
}

HRESULT
DocumentNode::DelegateTarget(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (!m_Owner)
        return E_ACCESSDENIED;
    if (IsEqualIID(Iid, IID_IHTMLDOMNode) || IsEqualIID(Iid, IID_IHTMLDOMNode2) || IsEqualIID(Iid, IID_IHTMLDOMNode3))
        return m_Owner->NodeInterface(Iid, Object);
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(Iid, Object);
}

HRESULT
Document::NodeInterface(REFIID Iid, void **Object)
{
    assert(Object);
    *Object = m_Bridges.Find(Iid, static_cast<BridgeOwner *>(this), DocumentNodeBridges);
    if (!*Object)
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

HRESULT
DocumentNode::QueryService(REFGUID Service, REFIID Iid, void **Object)
{
    IServiceProvider *Services = nullptr;
    IHTMLWindow2 *Found = nullptr;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualGUID(Service, SID_SContainerDispatch))
        return QueryInterface(Iid, Object);
    if (!m_Owner)
        return E_NOINTERFACE;
    if (IsEqualGUID(Service, IID_IActiveScriptSite))
    {
        if (SUCCEEDED(m_Owner->QueryForeignSite(Iid, Object)))
            return S_OK;
        hr = m_Owner->get_parentWindow(&Found);
        if (FAILED(hr))
            return hr;
        hr = static_cast<Window *>(Found)->QueryScriptSite(Iid, Object);
        Found->Release();
        return hr;
    }
    hr = static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(IID_IServiceProvider, (void **)&Services);
    if (FAILED(hr))
        return hr;
    hr = Services->QueryService(Service, Iid, Object);
    Services->Release();
    return hr;
}

HRESULT
Document::GetNode(IHTMLDocument2 **Value)
{
    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (m_Node)
    {
        m_Node->AddRef();
    }
    else
    {
        m_Node = new (std::nothrow) DocumentNode(this);
        if (!m_Node)
            return E_OUTOFMEMORY;
    }
    *Value = static_cast<IHTMLDocument2 *>(m_Node);
    return S_OK;
}

bool
Document::IsNode(IUnknown *Object)
{
    return m_Node && SameObject(Object, static_cast<IHTMLDocument2 *>(m_Node));
}

STDMETHODIMP
Window::execScript(BSTR Code, BSTR Language, VARIANT *Result)
{
    ScriptValue Value;

    if (Language && *Language && !ScriptHost::IsJavaScript(Language))
    {
        if (!m_Owner)
            return E_ACCESSDENIED;
        return m_Owner->RunForeignScript(Language, Code ? Code : L"", Result);
    }
    if (Result)
        VariantInit(Result);
    if (!Code || !*Code)
        return E_INVALIDARG;
    if (!m_Owner)
        return E_ACCESSDENIED;
    if (!m_Owner->Evaluate(WideToUtf8(Code), Value, true))
        return E_FAIL;
    return Value.Type == ScriptValue::Kind::Error ? SCRIPT_E_REPORTED : S_OK;
}

STDMETHODIMP
Window::get_external(IDispatch **Value)
{
    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!m_Owner)
        return E_ACCESSDENIED;
    *Value = m_Owner->External();
    return S_OK;
}

Document::Document(IUnknown *Outer) : BridgeImplIHTMLDocument2(this), BridgeImplIHTMLDocument3(this), m_Outer(Outer)
{
}

Document::~Document()
{
    assert(!m_OpenFrame);
    assert(!m_Loading);
    Revoke();
    if (m_PendingNavigate)
        m_PendingNavigate->Release();
    for (IMoniker *&Moniker : m_OleMonikers)
    {
        if (Moniker)
            Moniker->Release();
        Moniker = nullptr;
    }
    if (m_Accel)
        DestroyAcceleratorTable(m_Accel);
    if (m_Window)
        m_Window->Detach(m_Url);
    if (m_FrameParent)
        m_FrameParent->Release();
    if (m_Node)
        m_Node->Detach();
    if (m_HostSecurity)
    {
        m_HostSecurity->Detach();
        m_HostSecurity->Release();
    }
    if (m_AdviseHolder)
        m_AdviseHolder->Release();
    if (m_View)
    {
        KillTimer(m_View, LNTWEB_UPDATE_TIMER);
        RemovePropW(m_View, LNTWEB_DOCUMENT_PROP);
        SetViewSink(m_View, nullptr);
        DestroyWindow(m_View);
    }
    if (m_Parking)
    {
        SetWindowLongPtrW(m_Parking, GWLP_USERDATA, 0);
        DestroyWindow(m_Parking);
    }
    ReleaseSite();
    ReleasePlugins();
    ReleaseHosts();
    ReleaseHostServices();
    if (m_UIHandler)
        m_UIHandler->Release();
    if (m_Site)
        m_Site->Release();
    if (m_Moniker)
        m_Moniker->Release();
    if (m_CommitMoniker)
        m_CommitMoniker->Release();
}

bool
Document::Initialize()
{
    WNDCLASSEXW Class = { sizeof(Class) };
    LNTWEB_HOST Host = { sizeof(Host) };

    if (!GetClassInfoExW(Module, LNTWEB_DOCUMENT_CLASS, &Class))
    {
        Class.cbSize = sizeof(Class);
        Class.lpfnWndProc = ParkingProc;
        Class.hInstance = Module;
        Class.lpszClassName = LNTWEB_DOCUMENT_CLASS;
        if (!RegisterClassExW(&Class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return false;
    }
    m_Parking = CreateWindowExW(0, LNTWEB_DOCUMENT_CLASS, nullptr, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, Module,
                                nullptr);
    if (!m_Parking)
        return false;
    SetWindowLongPtrW(m_Parking, GWLP_USERDATA, (LONG_PTR)this);
    Host.Fetch = FetchUrl;
    Host.Request = RequestUrl;
    Host.Free = FreeData;
    Host.Context = this;
    Host.Navigate = NavigateThunk;
    m_View = CreateViewWindow(m_Parking, 1, &Host, L"Internet Explorer_Server", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_TABSTOP);
    if (!m_View)
        return false;
    ShowWindow(m_View, SW_HIDE);
    SetViewSink(m_View, this);
    SetPropW(m_View, LNTWEB_DOCUMENT_PROP, (HANDLE)this);
    return true;
}

LRESULT CALLBACK
Document::ParkingProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)
{
    Document *Self = (Document *)GetWindowLongPtrW(Hwnd, GWLP_USERDATA);

    if (Message == WM_LNTWEB_WRITTEN)
    {
        ScriptValue Ignored;

        if (Self)
            Self->Evaluate("__lntInteractive()", Ignored);
        return 0;
    }
    if (Message == WM_LNTWEB_START)
    {
        if (Self)
            Self->Start();
        return 0;
    }
    if (Message == WM_LNTWEB_SCROLLTO)
    {
        if (Self && Self->m_PendingScroll == (int)WParam)
        {
            Self->m_PendingScroll = -1;
            SetViewScroll(Self->m_View, (int)WParam);
        }
        return 0;
    }
    if (Message == WM_LNTWEB_PROGRESS)
    {
        if (Self)
        {
            Self->m_ProgressQueued = false;
            Self->ProgressTask();
        }
        return 0;
    }
    if (Message == WM_LNTWEB_DOWNLOADING)
    {
        if (Self)
        {
            Self->m_DownloadQueued = false;
            Self->DownloadingTask();
        }
        return 0;
    }
    if (Message == WM_LNTWEB_SCRIPTURL)
    {
        if (Self)
            Self->ScriptUrlTask();
        return 0;
    }
    if (Message == WM_LNTWEB_LOADNAVIGATE)
    {
        if (Self)
            Self->NavigateTask();
        return 0;
    }
    if (Message == WM_LNTWEB_REFRESH)
    {
        if (Self)
            Self->Reload();
        return 0;
    }
    if (Message == WM_LNTWEB_DESIGNMODE)
    {
        if (Self && Self->m_UserMode != UserMode::Edit)
            Self->EnterDesignMode();
        return 0;
    }
    return DefWindowProcW(Hwnd, Message, WParam, LParam);
}

VOID CALLBACK
Document::UpdateTimerProc(HWND Hwnd, UINT, UINT_PTR, DWORD)
{
    Document *Self = (Document *)GetPropW(Hwnd, LNTWEB_DOCUMENT_PROP);

    if (Self)
        Self->OnUpdateTimer();
}

IOleCommandTarget *
Document::ClientCommandTarget()
{
    IOleCommandTarget *Target = nullptr;

    if (!m_Site || FAILED(m_Site->QueryInterface(IID_IOleCommandTarget, (void **)&Target)))
        return nullptr;
    return Target;
}

void
Document::ReleaseHostServices()
{
    if (m_DocObjectService)
        m_DocObjectService->Release();
    if (m_WebBrowser)
        m_WebBrowser->Release();
    if (m_BrowserService)
        m_BrowserService->Release();
    if (m_TravelLog)
        m_TravelLog->Release();
    m_DocObjectService = nullptr;
    m_WebBrowser = nullptr;
    m_BrowserService = nullptr;
    m_TravelLog = nullptr;
}

void
Document::SetProgress(IOleCommandTarget *Target)
{
    VARIANT Progress;

    V_VT(&Progress) = VT_I4;
    V_I4(&Progress) = 0;
    Target->Exec(nullptr, OLECMDID_SETPROGRESSMAX, OLECMDEXECOPT_DONTPROMPTUSER, &Progress, nullptr);
    V_VT(&Progress) = VT_I4;
    V_I4(&Progress) = 0;
    Target->Exec(nullptr, OLECMDID_SETPROGRESSPOS, OLECMDEXECOPT_DONTPROMPTUSER, &Progress, nullptr);
}

void
Document::SetStatusText(PCWSTR Text)
{
    if (m_Frame)
        m_Frame->SetStatusText(Text);
}

void
Document::SetDownloadState(LONG State)
{
    IOleCommandTarget *Target = ClientCommandTarget();

    if (Target)
    {
        VARIANT Value;

        V_VT(&Value) = VT_I4;
        V_I4(&Value) = State;
        Target->Exec(nullptr, OLECMDID_SETDOWNLOADSTATE, OLECMDEXECOPT_DONTPROMPTUSER, &Value, nullptr);
        Target->Release();
    }
    m_DownloadState = State;
}

void
Document::CallDocView84()
{
    IOleCommandTarget *Target = ClientCommandTarget();
    VARIANT Result;

    if (!Target)
        return;
    VariantInit(&Result);
    if (SUCCEEDED(Target->Exec(&CGID_ShellDocView, 84, 0, nullptr, &Result)))
        VariantClear(&Result);
    Target->Release();
}

void
Document::QueryPendingUrl()
{
    BSTR Pending = nullptr;

    if (!m_DocObjectService || m_UserMode == UserMode::Edit)
        return;
    /* TODO: use the pending URL the container reports */
    if (SUCCEEDED(m_DocObjectService->GetPendingUrl(&Pending)))
        SysFreeString(Pending);
}

void
Document::QueryLoadAmbients()
{
    VARIANT Value;

    if (!m_Site)
        return;
    if (SUCCEEDED(GetAmbient(m_Site, DISPID_AMBIENT_SILENT, &Value)))
        VariantClear(&Value);
    if (SUCCEEDED(GetAmbient(m_Site, DISPID_AMBIENT_OFFLINEIFNOTCONNECTED, &Value)))
        VariantClear(&Value);
}

bool
Document::FrameNavigating(IUnknown *Frame, std::string &Url, bool First)
{
    IDispatch *Window = nullptr;
    LPOLESTR Translated = nullptr;
    BOOL Cancel = FALSE;
    std::wstring Wide = Utf8ToWide(Url);

    assert(Frame && !Wide.empty());
    AddRef();
    QueryLoadAmbients();
    if (m_UIHandler && m_UIHandler->TranslateUrl(0, &Wide[0], &Translated) == S_OK && Translated && *Translated)
    {
        Wide = Translated;
        Url = WideToUtf8(Wide);
    }
    CoTaskMemFree(Translated);
    /* FIXME: Windows sends ShellDocView 37 once while the frames of a document load; the step that sends it is unverified */
    if (First)
        ExecDocView37();
    if (m_DocObjectService && SUCCEEDED(Frame->QueryInterface(IID_IDispatch, (void **)&Window)))
    {
        /* TODO: pass the name of the frame element */
        m_DocObjectService->FireBeforeNavigate2(Window, Wide.c_str(), 0, nullptr, nullptr, 0, nullptr, FALSE, &Cancel);
        Window->Release();
        if (!Cancel && m_DocObjectService)
            m_DocObjectService->FireDownloadBegin();
    }
    Release();
    return !Cancel;
}

void
Document::FrameNavigated(IUnknown *Frame)
{
    IHTMLWindow2 *Window = nullptr;

    assert(Frame);
    if (!m_DocObjectService || FAILED(Frame->QueryInterface(IID_IHTMLWindow2, (void **)&Window)))
        return;
    AddRef();
    m_DocObjectService->FireNavigateComplete2(Window, navNoHistory | navNoReadFromCache);
    Window->Release();
    Release();
}

void
Document::FrameLoaded(IUnknown *Frame, const std::string &Url)
{
    IOleCommandTarget *Target;
    IHTMLWindow2 *Window = nullptr;
    BOOL Error = FALSE;

    assert(Frame);
    AddRef();
    /* TODO: show the error page of a frame whose URL the container reports as an error URL */
    if (m_DocObjectService)
        m_DocObjectService->IsErrorUrl(Utf8ToWide(Url).c_str(), &Error);
    Target = ClientCommandTarget();
    if (Target)
    {
        Target->Exec(nullptr, OLECMDID_HTTPEQUIV_DONE, 0, nullptr, nullptr);
        Target->Release();
    }
    if (m_DocObjectService)
        m_DocObjectService->FireDownloadComplete();
    if (m_DocObjectService && SUCCEEDED(Frame->QueryInterface(IID_IHTMLWindow2, (void **)&Window)))
    {
        m_DocObjectService->FireDocumentComplete(Window, navNoHistory);
        Window->Release();
    }
    Release();
}

void
Document::ExecNavigateWindow()
{
    IOleCommandTarget *Target = ClientCommandTarget();
    IHTMLWindow2 *Window = nullptr;
    VARIANT In, Out;

    if (!Target)
        return;
    if (SUCCEEDED(get_parentWindow(&Window)) && Window)
    {
        V_VT(&In) = VT_UNKNOWN;
        V_UNKNOWN(&In) = Window;
        VariantInit(&Out);
        Target->Exec(&CGID_ShellDocView, 63, 0, &In, &Out);
        VariantClear(&Out);
        Window->Release();
    }
    Target->Release();
}

void
Document::PrepareForBinding(IMoniker *Moniker, const std::string &Url)
{
    QueryLoadAmbients();
    /* htmldoc test_editing_mode: a UI update armed before a new load is not delivered once it starts */
    m_Update &= ~LNTWEB_UPDATE_UI;
    m_StreamLoad = false;
    m_NavigatedLoad = false;
    UpdateDoc(m_Moniker ? LNTWEB_UPDATE_TITLE | LNTWEB_UPDATE_UI : LNTWEB_UPDATE_TITLE);
    SetMoniker(Moniker);
    m_Url = Url;
    ExecDocView37();
}

void
Document::ExecDocView37()
{
    IOleCommandTarget *Target = ClientCommandTarget();
    VARIANT Value;

    if (!Target)
        return;
    V_VT(&Value) = VT_I4;
    V_I4(&Value) = 0;
    Target->Exec(&CGID_ShellDocView, 37, 0, &Value, nullptr);
    Target->Release();
}

void
Document::QueueDownload(const std::wstring &Url, bool SetDownload)
{
    if (m_Frame && !m_ProgressQueued)
        m_ProgressQueued = PostMessageW(m_Parking, WM_LNTWEB_PROGRESS, 0, 0) != FALSE;
    m_DownloadingUrl = Url;
    m_SetDownload = SetDownload;
    if (!m_DownloadQueued)
        m_DownloadQueued = PostMessageW(m_Parking, WM_LNTWEB_DOWNLOADING, 0, 0) != FALSE;
}

void
Document::ProgressTask()
{
    IOleCommandTarget *Target;

    AddRef();
    Target = ClientCommandTarget();
    if (Target)
    {
        SetProgress(Target);
        Target->Release();
    }
    if ((m_UserMode == UserMode::Edit || (m_NavigatedLoad && !m_CommitMoniker)) && m_UIHandler)
    {
        DOCHOSTUIINFO Info = {};

        Info.cbSize = sizeof(Info);
        if (SUCCEEDED(m_UIHandler->GetHostInfo(&Info)))
        {
            CoTaskMemFree(Info.pchHostCss);
            CoTaskMemFree(Info.pchHostNS);
        }
    }
    Release();
}

void
Document::DownloadingTask()
{
    AddRef();
    if (m_Frame)
    {
        std::wstring Text = L"Downloading from " + m_DownloadingUrl + L"...";

        SetStatusText(Text.c_str());
    }
    if (m_SetDownload)
        SetDownloadState(1);
    if (m_Mhtml)
    {
        IOleCommandTarget *Target = ClientCommandTarget();

        if (Target)
        {
            VARIANT Value;

            V_VT(&Value) = VT_I4;
            V_I4(&Value) = 0;
            Target->Exec(&CGID_ShellDocView, 37, 0, &Value, nullptr);
            Target->Release();
        }
    }
    if (m_Site)
    {
        m_ViewObject.ViewChanged();
        if (m_UIHandler)
        {
            IDropTarget *Target = nullptr;

            if (SUCCEEDED(m_UIHandler->GetDropTarget(nullptr, &Target)) && Target)
                Target->Release();
        }
    }
    Release();
}

void
Document::UpdateDoc(DWORD Flags)
{
    if (!m_Update && m_WindowCreated)
        SetTimer(m_View, LNTWEB_UPDATE_TIMER, 100, UpdateTimerProc);
    m_Update |= Flags;
}

void
Document::UpdateTitle()
{
    IOleCommandTarget *Target;

    if (!(m_Update & LNTWEB_UPDATE_TITLE))
        return;
    m_Update &= ~LNTWEB_UPDATE_TITLE;
    Target = ClientCommandTarget();
    if (Target)
    {
        VARIANT Title;

        V_VT(&Title) = VT_BSTR;
        V_BSTR(&Title) = SysAllocString(L"");
        Target->Exec(nullptr, OLECMDID_SETTITLE, OLECMDEXECOPT_DONTPROMPTUSER, &Title, nullptr);
        SysFreeString(V_BSTR(&Title));
        Target->Release();
    }
}

void
Document::OnUpdateTimer()
{
    KillTimer(m_View, LNTWEB_UPDATE_TIMER);
    if (!m_Update)
        return;
    AddRef();
    if (m_Update & LNTWEB_UPDATE_UI)
    {
        IOleCommandTarget *Target;

        if (m_UIHandler)
            m_UIHandler->UpdateUI();
        Target = ClientCommandTarget();
        if (Target)
        {
            Target->Exec(nullptr, OLECMDID_UPDATECOMMANDS, OLECMDEXECOPT_DONTPROMPTUSER, nullptr, nullptr);
            Target->Release();
        }
    }
    UpdateTitle();
    m_Update = 0;
    Release();
}

void
Document::NotifyFocus()
{
    IOleControlSite *Site = nullptr;

    if (!m_Site || FAILED(m_Site->QueryInterface(IID_IOleControlSite, (void **)&Site)) || !Site)
        return;
    Site->OnFocus(m_Focus);
    Site->Release();
}

void
Document::ParseComplete()
{
    IOleCommandTarget *Target = ClientCommandTarget();
    VARIANT Result;

    if (m_UserMode == UserMode::Edit)
        UpdateDoc(LNTWEB_UPDATE_UI);
    if (Target)
    {
        VariantInit(&Result);
        if (SUCCEEDED(Target->Exec(&CGID_Explorer, 69, 0, nullptr, &Result)))
            VariantClear(&Result);
    }
    m_ViewObject.ViewChanged();
    NotifyChanged(1005);
    if (Target)
    {
        VariantInit(&Result);
        if (SUCCEEDED(Target->Exec(&CGID_Explorer, 69, 0, nullptr, &Result)))
            VariantClear(&Result);
        Target->Release();
    }
    if (m_DocObjectService && m_UserMode != UserMode::Edit && !m_Mhtml && !m_RefreshLoad &&
        (m_WebBrowser || m_DownloadState))
    {
        IHTMLWindow2 *Window = nullptr;

        if (SUCCEEDED(get_parentWindow(&Window)) && Window)
        {
            m_DocObjectService->FireNavigateComplete2(Window, 0);
            Window->Release();
        }
    }
}

void
Document::DocObjLoad()
{
    IOleCommandTarget *Target = ClientCommandTarget();

    if (m_UserMode == UserMode::Edit)
        UpdateDoc(LNTWEB_UPDATE_UI);
    if (m_DownloadState)
    {
        if (Target)
        {
            VARIANT Progress;

            V_VT(&Progress) = VT_I4;
            V_I4(&Progress) = 0;
            Target->Exec(nullptr, OLECMDID_SETPROGRESSPOS, OLECMDEXECOPT_DONTPROMPTUSER, &Progress, nullptr);
        }
        SetDownloadState(0);
    }
    if (Target)
    {
        SendHeadCommands(Target);
        Target->Exec(&CGID_MSHTML, IDM_PARSECOMPLETE, 0, nullptr, nullptr);
        Target->Exec(nullptr, OLECMDID_HTTPEQUIV_DONE, 0, nullptr, nullptr);
        Target->Release();
    }
}

void
Document::SendHeadCommands(IOleCommandTarget *Target)
{
    ScriptValue Head;
    size_t Start = 0, End;

    assert(Target);
    if (!Evaluate("(() => { const d = document; if (!d || !d.querySelectorAll) return ''; "
                  "const items = [...d.querySelectorAll('meta[http-equiv]')].map(m => m.getAttribute('http-equiv') + ': ' + "
                  "(m.getAttribute('content') || '')); const t = d.querySelector('title'); "
                  "return (t ? t.textContent : '') + '\\n' + items.join('\\n'); })()", Head) ||
        Head.Type != ScriptValue::Kind::String)
        return;
    End = Head.Text.find('\n');
    std::string Title = Head.Text.substr(0, End);
    if (End == std::string::npos)
        return;
    for (Start = End + 1; Start < Head.Text.size(); Start = End + 1)
    {
        VARIANT Header;

        End = Head.Text.find('\n', Start);
        if (End == std::string::npos)
            End = Head.Text.size();
        V_VT(&Header) = VT_BSTR;
        /* FIXME: the text Windows passes with OLECMDID_HTTPEQUIV is not known; this sends "name: content" */
        V_BSTR(&Header) = ToBstr(Head.Text.substr(Start, End - Start));
        if (V_BSTR(&Header))
            Target->Exec(nullptr, OLECMDID_HTTPEQUIV, 0, &Header, nullptr);
        VariantClear(&Header);
    }
    if (!Title.empty())
    {
        VARIANT Value;

        V_VT(&Value) = VT_BSTR;
        V_BSTR(&Value) = ToBstr(Title);
        if (V_BSTR(&Value))
            Target->Exec(nullptr, OLECMDID_SETTITLE, OLECMDEXECOPT_DONTPROMPTUSER, &Value, nullptr);
        VariantClear(&Value);
    }
}

void
Document::LoadCompleted()
{
    m_ViewObject.ViewChanged();
    SetStatusText(L"Done");
    UpdateTitle();
    if (m_DocObjectService)
    {
        IHTMLWindow2 *Window = nullptr;
        IHTMLElement *Active = nullptr;

        if (m_UserMode != UserMode::Edit && !m_RefreshLoad && SUCCEEDED(get_parentWindow(&Window)) && Window)
        {
            BOOL Error = FALSE;

            m_DocObjectService->IsErrorUrl(Utf8ToWide(m_Url).c_str(), &Error);
            if (m_DocObjectService)
                m_DocObjectService->FireDocumentComplete(Window, 0);
            Window->Release();
        }
        if (SUCCEEDED(static_cast<IHTMLDocument2 *>(this)->get_activeElement(&Active)))
        {
            m_DocObjectService->ActiveElementChanged(Active);
            if (Active)
                Active->Release();
        }
    }
}

STDMETHODIMP
Document::InnerUnknown::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    if (IsEqualIID(Iid, IID_IUnknown))
    {
        *Object = static_cast<IUnknown *>(this);
        AddRef();
        return S_OK;
    }
    return m_Owner->InnerQueryInterface(Iid, Object);
}

STDMETHODIMP
Document::QueryInterface(REFIID Iid, void **Object)
{
    if (m_Outer)
        return m_Outer->QueryInterface(Iid, Object);
    return InnerQueryInterface(Iid, Object);
}

HRESULT
Document::InnerQueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IHTMLDocument) || IsEqualIID(Iid, IID_IHTMLDocument2))
        *Object = static_cast<IHTMLDocument2 *>(this);
    else if (IsEqualIID(Iid, IID_IHTMLDocument3))
        *Object = static_cast<IHTMLDocument3 *>(this);
    else if (IsEqualIID(Iid, IID_IOleObject))
        *Object = static_cast<IOleObject *>(this);
    else if (IsEqualIID(Iid, IID_IOleDocument))
        *Object = static_cast<IOleDocument *>(this);
    else if (IsEqualIID(Iid, IID_IOleDocumentView))
        *Object = static_cast<IOleDocumentView *>(this);
    else if (IsEqualIID(Iid, IID_IOleWindow) || IsEqualIID(Iid, IID_IOleInPlaceObject) ||
             IsEqualIID(Iid, IID_IOleInPlaceObjectWindowless))
        *Object = static_cast<IOleInPlaceObjectWindowless *>(this);
    else if (IsEqualIID(Iid, IID_IOleInPlaceActiveObject))
        *Object = static_cast<IOleInPlaceActiveObject *>(this);
    else if (IsEqualIID(Iid, IID_IPersist) || IsEqualIID(Iid, IID_IPersistStreamInit))
        *Object = static_cast<IPersistStreamInit *>(this);
    else if (IsEqualIID(Iid, IID_IPersistMoniker))
        *Object = static_cast<IPersistMoniker *>(this);
    else if (IsEqualIID(Iid, IID_IConnectionPointContainer))
        *Object = static_cast<IConnectionPointContainer *>(this);
    else if (IsEqualIID(Iid, IID_IViewObject) || IsEqualIID(Iid, IID_IViewObject2) || IsEqualIID(Iid, IID_IViewObjectEx))
        *Object = static_cast<IViewObjectEx *>(&m_ViewObject);
    else if (IsEqualIID(Iid, IID_IObjectWithSite))
        *Object = static_cast<IObjectWithSite *>(&m_ObjectWithSite);
    else if (IsEqualIID(Iid, IID_IOleControl))
        *Object = static_cast<IOleControl *>(&m_OleControl);
    else if (IsEqualIID(Iid, IID_IOleCommandTarget))
        *Object = static_cast<IOleCommandTarget *>(&m_CommandTarget);
    else if (IsEqualIID(Iid, IID_IServiceProvider))
        *Object = static_cast<IServiceProvider *>(&m_ServiceProvider);
    else if (IsEqualIID(Iid, IID_ICustomDoc))
        *Object = static_cast<ICustomDoc *>(&m_CustomDoc);
    else if (IsEqualIID(Iid, IID_IObjectSafety))
        *Object = static_cast<IObjectSafety *>(&m_ObjectSafety);
    else if (IsEqualIID(Iid, IID_IOleContainer) || IsEqualIID(Iid, IID_IParseDisplayName))
        *Object = static_cast<IOleContainer *>(&m_OleContainer);
    else if (IsEqualIID(Iid, IID_ISupportErrorInfo))
        *Object = static_cast<ISupportErrorInfo *>(&m_SupportErrorInfo);
    else if (IsEqualIID(Iid, IID_IProvideClassInfo) || IsEqualIID(Iid, IID_IProvideClassInfo2) ||
             IsEqualIID(Iid, IID_IProvideMultipleClassInfo))
        *Object = static_cast<IProvideMultipleClassInfo *>(&m_ClassInfo);
    else if (IsEqualIID(Iid, IID_IPersistFile))
        *Object = static_cast<IPersistFile *>(&m_PersistFile);
    else if (IsEqualIID(Iid, IID_IPersistHistory))
        *Object = static_cast<IPersistHistory *>(&m_PersistHistory);
    else if (IsEqualIID(Iid, IID_IMonikerProp))
        *Object = static_cast<IMonikerProp *>(&m_MonikerProp);
    else if (IsEqualIID(Iid, IID_IHlinkTarget))
        *Object = static_cast<IHlinkTarget *>(&m_HlinkTarget);
    else if (IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IDispatchEx))
        *Object = static_cast<IDispatchEx *>(&m_DispatchEx);
    else if (IsEqualIID(Iid, IID_ITargetContainer))
        *Object = static_cast<ITargetContainer *>(&m_TargetContainer);
    else if (IsEqualIID(Iid, IID_IMarkupServices))
        *Object = static_cast<IMarkupServices *>(&m_MarkupServices);
    else if (IsEqualIID(Iid, DIID_DispHTMLDocument))
        *Object = static_cast<IHTMLDocument2 *>(this);
    else if (!IsEqualIID(Iid, IID_IEventTarget) || !LegacyDispatchMode(this))
        *Object = m_Bridges.Find(Iid, static_cast<BridgeOwner *>(this), DocumentBridges);
    if (!*Object)
    {
        Trace("document QI miss " + GuidText(Iid));
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

ULONG
Document::InnerRelease()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
    {
        m_Refs = 1;
        delete this;
    }
    return Refs;
}

STDMETHODIMP
Document::GetTypeInfoCount(UINT *Count)
{
    return BridgeTypeInfoCount(Count);
}

STDMETHODIMP
Document::GetTypeInfo(UINT Index, LCID, ITypeInfo **Info)
{
    return BridgeTypeInfo(DIID_DispHTMLDocument, Index, Info);
}

STDMETHODIMP
Document::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    return NamesForFlags(Names, Count, 0, Ids);
}

HRESULT
Document::NamesForFlags(LPOLESTR *Names, UINT Count, DWORD Flags, DISPID *Ids)
{
    bool Legacy = LegacyDispatchMode(this);
    ScriptValue Own;

    if (SUCCEEDED(m_Typed.Lookup(Legacy ? LegacyDocumentBridges : DocumentBridges, Names, Count, Ids)))
    {
        if (!SelectorHidden(this, m_Typed.Owner(Ids[0]), Flags))
            return S_OK;
        Ids[0] = DISPID_UNKNOWN;
        return DISP_E_UNKNOWNNAME;
    }
    if (Legacy && Names && Ids && Count)
    {
        std::string Name = Quote(WideToUtf8(Names[0]));

        if (!Evaluate("Object.prototype.hasOwnProperty.call(document, " + Name + ") || __lntNamedItem(document, " + Name + ")",
                      Own) ||
            Own.Type != ScriptValue::Kind::Boolean || !Own.Boolean)
        {
            Ids[0] = DISPID_UNKNOWN;
            return DISP_E_UNKNOWNNAME;
        }
    }
    return DynamicIds("document", Names, Count, Ids);
}

STDMETHODIMP
Document::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                 UINT *ArgError)
{
    if (Id == DISPID_READYSTATE && (Flags & DISPATCH_PROPERTYGET))
    {
        if (!Result)
            return E_POINTER;
        V_VT(Result) = VT_I4;
        V_I4(Result) = m_State;
        return S_OK;
    }
    if (Id == DISPID_VALUE && (Flags & DISPATCH_PROPERTYGET) && (!Params || !Params->cArgs))
    {
        HRESULT hr;

        if (!Result)
            return E_POINTER;
        V_VT(Result) = VT_BSTR;
        hr = static_cast<IHTMLDocument2 *>(this)->toString(&V_BSTR(Result));
        if (FAILED(hr))
            V_VT(Result) = VT_EMPTY;
        return hr;
    }
    if (const BridgeEntry *Entry = m_Typed.Owner(Id))
    {
        IUnknown *Typed;

        if (IsEqualIID(*Entry->Iid, IID_IHTMLDocument2))
            Typed = static_cast<IHTMLDocument2 *>(this);
        else if (IsEqualIID(*Entry->Iid, IID_IHTMLDocument3))
            Typed = static_cast<IHTMLDocument3 *>(this);
        else
            Typed = m_Bridges.Find(Entry, static_cast<BridgeOwner *>(this));
        if (!Typed)
            return E_OUTOFMEMORY;
        return BridgeInvoke(Typed, *Entry->Iid, Id, Flags, Params, Result, Exception, ArgError);
    }
    return DynamicInvoke("document", Id, Flags, Params, Result);
}

HRESULT
Document::GetString(const std::string &Code, BSTR *Value)
{
    ScriptValue Found;

    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!Evaluate(Code, Found) || Found.Type == ScriptValue::Kind::Error)
        return E_FAIL;
    *Value = ToBstr(Found.Type == ScriptValue::Kind::String ? Found.Text : std::string());
    return S_OK;
}

STDMETHODIMP
Document::get_Script(IDispatch **Value)
{
    IHTMLWindow2 *Found = nullptr;
    HRESULT hr;

    if (!Value)
        return E_POINTER;
    hr = get_parentWindow(&Found);
    *Value = Found;
    return hr;
}

static HRESULT
CurrentLocation(BridgeImplIHTMLWindow2 *Source, IHTMLLocation **Current)
{
    Document *Owner = static_cast<Window *>(Source)->Owner();

    if (!Owner)
        return Source->BridgeImplIHTMLWindow2::get_location(Current);
    return Owner->BridgeImplIHTMLDocument2::get_location(Current);
}

static HRESULT
DetachedLocation(BridgeImplIHTMLWindow2 *Source, bool Protocol, BSTR *Value)
{
    if (!Source || static_cast<Window *>(Source)->Owner())
        return S_FALSE;
    if (!Value)
        return E_POINTER;
    /* FIXME: only href, protocol and toString answer from the released document's URL; the other members fail */
    std::wstring Url = Utf8ToWide(static_cast<Window *>(Source)->DetachedUrl());
    size_t Colon = Url.find(L':');
    if (Url.empty())
        Url = L"about:blank";
    if (Protocol)
        Url = Colon == std::wstring::npos ? std::wstring(L"about:") : Url.substr(0, Colon + 1);
    *Value = SysAllocString(Url.c_str());
    return *Value ? S_OK : E_OUTOFMEMORY;
}

class ScriptCaller final : public IServiceProvider
{
public:
    explicit ScriptCaller(Window *Owner) : m_Owner(Owner) { static_cast<IHTMLWindow2 *>(m_Owner)->AddRef(); }

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        *Object = nullptr;
        if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IServiceProvider))
            return E_NOINTERFACE;
        *Object = static_cast<IServiceProvider *>(this);
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
            delete this;
        return Refs;
    }
    STDMETHODIMP QueryService(REFGUID Service, REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        *Object = nullptr;
        if (IsEqualGUID(Service, SID_GetCaller))
            return S_OK;
        if (!IsEqualGUID(Service, IID_IActiveScriptSite))
            return E_NOINTERFACE;
        return m_Owner->QueryScriptSite(Iid, Object);
    }

private:
    ~ScriptCaller() { static_cast<IHTMLWindow2 *>(m_Owner)->Release(); }

    LONG m_Refs = 1;
    Window *m_Owner;
};

STDMETHODIMP
Document::get_location(IHTMLLocation **Value)
{
    IHTMLWindow2 *Owner = nullptr;
    HRESULT hr;

    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    hr = get_parentWindow(&Owner);
    if (FAILED(hr))
        return hr;
    if (!Owner)
        return E_UNEXPECTED;
    hr = Owner->get_location(Value);
    Owner->Release();
    return hr;
}

STDMETHODIMP
Document::get_parentWindow(IHTMLWindow2 **Value)
{
    if (!Value)
        return E_POINTER;
    if (m_Window)
    {
        m_Window->AddRef();
    }
    else
    {
        m_Window = new (std::nothrow) Window(this);
        if (!m_Window)
            return E_OUTOFMEMORY;
    }
    *Value = m_Window;
    return S_OK;
}

STDMETHODIMP
Document::get_body(IHTMLElement **Value)
{
    ScriptValue Found;

    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!Evaluate("document.body", Found))
        return E_FAIL;
    return ToElement(Found, Value);
}

STDMETHODIMP
Document::get_documentElement(IHTMLElement **Value)
{
    ScriptValue Found;

    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!Evaluate("document.documentElement", Found))
        return E_FAIL;
    return ToElement(Found, Value);
}

STDMETHODIMP
Document::getElementById(BSTR Id, IHTMLElement **Value)
{
    ScriptValue Found;

    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!Evaluate("document.getElementById(" + Quote(Id ? WideToUtf8(Id) : std::string()) + ")", Found))
        return E_FAIL;
    return ToElement(Found, Value);
}

STDMETHODIMP
Document::get_title(BSTR *Value)
{
    return GetString("document.title", Value);
}

STDMETHODIMP
Document::put_title(BSTR Value)
{
    ScriptValue Found;

    if (!Evaluate("__lntBridge(document, \"IHTMLDocument2\", \"title\", 2, [" + Quote(Value ? WideToUtf8(Value) : std::string()) + "])",
                  Found) ||
        Found.Type == ScriptValue::Kind::Error)
    {
        return E_FAIL;
    }
    return S_OK;
}

STDMETHODIMP
Document::get_URL(BSTR *Value)
{
    if (!Value)
        return E_POINTER;
    *Value = SysAllocString(Utf8ToWide(m_Url).c_str());
    return *Value ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
Document::get_readyState(BSTR *Value)
{
    static const PCWSTR Names[] = { L"uninitialized", L"loading", L"loaded", L"interactive", L"complete" };

    if (!Value)
        return E_POINTER;
    *Value = SysAllocString(Names[m_State]);
    return *Value ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
Document::SetClientSite(IOleClientSite *Site)
{
    Trace(Site ? "SetClientSite" : "SetClientSite(NULL)");
    IServiceProvider *Services = nullptr;
    IOleWindow *OleWindow = nullptr;
    IOleCommandTarget *Target;
    bool HostUISetup;

    if (Site == m_Site)
        return S_OK;
    if (!Site)
    {
        ReleasePlugins();
        InPlaceDeactivate();
    }
    if (m_Site)
        m_UserMode = UserMode::Unknown;
    if (m_UIHandler && !m_CustomUI)
    {
        m_UIHandler->Release();
        m_UIHandler = nullptr;
    }
    ReleaseHostServices();
    if (m_Site)
        m_Site->Release();
    m_Site = Site;
    if (!m_Site)
        return S_OK;
    m_Site->AddRef();
    HostUISetup = m_HostUISetup;
    if (!m_UIHandler)
    {
        m_CustomUI = false;
        if (FAILED(m_Site->QueryInterface(IID_IDocHostUIHandler, (void **)&m_UIHandler)))
            m_UIHandler = nullptr;
    }
    if (m_UIHandler)
    {
        DOCHOSTUIINFO Info = {};

        Info.cbSize = sizeof(Info);
        if (SUCCEEDED(m_UIHandler->GetHostInfo(&Info)))
        {
            CoTaskMemFree(Info.pchHostCss);
            CoTaskMemFree(Info.pchHostNS);
        }
        if (!HostUISetup)
        {
            IDocHostUIHandler2 *Handler2 = nullptr;
            LPOLESTR KeyPath = nullptr;

            if (m_UIHandler->GetOptionKeyPath(&KeyPath, 0) == S_OK && KeyPath)
                CoTaskMemFree(KeyPath);
            if (SUCCEEDED(m_UIHandler->QueryInterface(IID_IDocHostUIHandler2, (void **)&Handler2)) && Handler2)
            {
                KeyPath = nullptr;
                if (Handler2->GetOverrideKeyPath(&KeyPath, 0) == S_OK && KeyPath)
                    CoTaskMemFree(KeyPath);
                Handler2->Release();
            }
            m_HostUISetup = true;
        }
    }
    if (SUCCEEDED(m_Site->QueryInterface(IID_IOleWindow, (void **)&OleWindow)) && OleWindow)
    {
        HWND Ignored = nullptr;

        OleWindow->GetWindow(&Ignored);
        OleWindow->Release();
    }
    if (SUCCEEDED(m_Site->QueryInterface(IID_IServiceProvider, (void **)&Services)) && Services)
    {
        if (FAILED(Services->QueryService(IID_IShellBrowser, IID_IBrowserService, (void **)&m_BrowserService)))
            m_BrowserService = nullptr;
        if (m_BrowserService && FAILED(m_BrowserService->GetTravelLog(&m_TravelLog)))
            m_TravelLog = nullptr;
    }
    Target = ClientCommandTarget();
    if (Target)
    {
        OLECMD Command = { OLECMDID_SETPROGRESSTEXT, 0 };

        if (!HostUISetup)
        {
            IHTMLWindow2 *Window = nullptr;

            if (SUCCEEDED(get_parentWindow(&Window)) && Window)
            {
                VARIANT Value;

                V_VT(&Value) = VT_UNKNOWN;
                V_UNKNOWN(&Value) = Window;
                Target->Exec(&CGID_DocHostCmdPriv, DOCHOST_DOCCANNAVIGATE, 0, &Value, nullptr);
                Window->Release();
            }
            if (m_BrowserService)
            {
                if (FAILED(m_BrowserService->QueryInterface(IID_IDocObjectService, (void **)&m_DocObjectService)))
                    m_DocObjectService = nullptr;
                if (m_DocObjectService && Services &&
                    FAILED(Services->QueryService(IID_IWebBrowserApp, IID_IWebBrowser2, (void **)&m_WebBrowser)))
                {
                    m_WebBrowser = nullptr;
                }
            }
        }
        CallDocView84();
        Target->QueryStatus(nullptr, 1, &Command, nullptr);
        SetProgress(Target);
        Target->Release();
    }
    if (Services)
        Services->Release();
    if (m_UserMode == UserMode::Unknown)
        m_OleControl.OnAmbientPropertyChange(DISPID_AMBIENT_USERMODE);
    m_OleControl.OnAmbientPropertyChange(DISPID_AMBIENT_OFFLINEIFNOTCONNECTED);
    {
        VARIANT Silent;

        if (SUCCEEDED(GetAmbient(m_Site, DISPID_AMBIENT_SILENT, &Silent)))
            VariantClear(&Silent);
    }
    m_OleControl.OnAmbientPropertyChange(DISPID_AMBIENT_USERAGENT);
    m_OleControl.OnAmbientPropertyChange(DISPID_AMBIENT_PALETTE);
    return S_OK;
}

STDMETHODIMP
Document::GetClientSite(IOleClientSite **Site)
{
    if (!Site)
        return E_POINTER;
    *Site = m_Site;
    if (m_Site)
        m_Site->AddRef();
    return S_OK;
}

STDMETHODIMP
Document::Close(DWORD)
{
    ScriptValue Ignored;

    Trace("Close");
    StopLoading();
    RunHook("__lntUnload()", Ignored);
    CloseFrame();
    InPlaceDeactivate();
    Revoke();
    LockContainer(false);
    if (m_AdviseHolder)
        m_AdviseHolder->SendOnClose();
    return S_OK;
}

STDMETHODIMP
Document::DoVerb(LONG Verb, LPMSG, IOleClientSite *ActiveSite, LONG, HWND, LPCRECT Rect)
{
    Trace("DoVerb " + std::to_string(Verb));
    IOleClientSite *Site = ActiveSite ? ActiveSite : m_Site;
    IOleDocumentSite *DocumentSite = nullptr;
    IOleInPlaceSite *InPlaceSite = nullptr;
    HRESULT hr;

    switch (Verb)
    {
        case OLEIVERB_SHOW:
        case OLEIVERB_PRIMARY:
        case OLEIVERB_UIACTIVATE:
        case OLEIVERB_INPLACEACTIVATE:
            break;
        case OLEIVERB_HIDE:
            return InPlaceDeactivate();
        default:
            return OLEOBJ_S_INVALIDVERB;
    }
    if (!Site)
        return E_INVALIDARG;
    if (SUCCEEDED(Site->QueryInterface(IID_IOleDocumentSite, (void **)&DocumentSite)) && DocumentSite)
    {
        LockContainer(true);
        hr = DocumentSite->ActivateMe(static_cast<IOleDocumentView *>(this));
        DocumentSite->Release();
        return hr;
    }
    hr = Site->QueryInterface(IID_IOleInPlaceSite, (void **)&InPlaceSite);
    if (FAILED(hr) || !InPlaceSite)
    {
        Trace("DoVerb: site has no IOleInPlaceSite");
        return E_NOINTERFACE;
    }
    if (Rect)
        m_Rect = *Rect;
    hr = Activate(InPlaceSite, Rect, Verb != OLEIVERB_INPLACEACTIVATE);
    InPlaceSite->Release();
    return hr;
}

STDMETHODIMP
Document::GetUserClassID(CLSID *Clsid)
{
    return GetClassID(Clsid);
}

STDMETHODIMP
Document::SetExtent(DWORD Aspect, SIZEL *Size)
{
    if (!Size)
        return E_INVALIDARG;
    if (Size->cx < 0 || Size->cy < 0)
        return E_FAIL;
    if (Aspect != DVASPECT_CONTENT)
        return E_INVALIDARG;
    m_Extent = *Size;
    return S_OK;
}

STDMETHODIMP
Document::GetExtent(DWORD Aspect, SIZEL *Size)
{
    if (!Size || Aspect != DVASPECT_CONTENT)
        return E_INVALIDARG;
    *Size = m_Extent;
    return S_OK;
}

STDMETHODIMP
Document::Advise(IAdviseSink *Sink, DWORD *Cookie)
{
    HRESULT hr;

    if (!Cookie)
        return E_INVALIDARG;
    if (!Sink)
    {
        *Cookie = 0;
        return E_INVALIDARG;
    }
    if (!m_AdviseHolder)
    {
        hr = CreateOleAdviseHolder(&m_AdviseHolder);
        if (FAILED(hr))
        {
            m_AdviseHolder = nullptr;
            return hr;
        }
    }
    return m_AdviseHolder->Advise(Sink, Cookie);
}

STDMETHODIMP
Document::Unadvise(DWORD Cookie)
{
    if (!m_AdviseHolder)
        return OLE_E_NOCONNECTION;
    return m_AdviseHolder->Unadvise(Cookie);
}

STDMETHODIMP
Document::EnumAdvise(IEnumSTATDATA **Advise)
{
    if (!Advise)
        return E_INVALIDARG;
    *Advise = nullptr;
    if (!m_AdviseHolder)
        return S_OK;
    return m_AdviseHolder->EnumAdvise(Advise);
}

void
Document::Draw(HDC Dc, const RECT &Bounds)
{
    RECT Client = {};
    HDC Memory;
    HBITMAP Bitmap;
    HGDIOBJ Old;

    if (m_View)
        GetClientRect(m_View, &Client);
    int Width = Client.right > 0 ? Client.right : 1;
    int Height = Client.bottom > 0 ? Client.bottom : 1;
    Memory = CreateCompatibleDC(Dc);
    Bitmap = Memory ? CreateCompatibleBitmap(Dc, Width, Height) : nullptr;
    if (!Bitmap)
    {
        if (Memory)
            DeleteDC(Memory);
        FillRect(Dc, &Bounds, (HBRUSH)GetStockObject(WHITE_BRUSH));
        return;
    }
    Old = SelectObject(Memory, Bitmap);
    PatBlt(Memory, 0, 0, Width, Height, WHITENESS);
    if (m_View && Client.right > 0 && Client.bottom > 0)
        SendMessageW(m_View, WM_PRINTCLIENT, (WPARAM)Memory, PRF_CLIENT);
    SetStretchBltMode(Dc, COLORONCOLOR);
    StretchBlt(Dc, Bounds.left, Bounds.top, Bounds.right - Bounds.left, Bounds.bottom - Bounds.top, Memory, 0, 0, Width,
               Height, SRCCOPY);
    SelectObject(Memory, Old);
    DeleteObject(Bitmap);
    DeleteDC(Memory);
}

STDMETHODIMP
Document::GetMiscStatus(DWORD, DWORD *Status)
{
    *Status = 0;
    return S_OK;
}

HRESULT
Document::Activate(IOleInPlaceSite *Site, LPCRECT Rect, bool UI)
{
    HRESULT hr;

    if (m_ActiveSite && m_ActiveSite != Site)
        InPlaceDeactivate();
    if (!m_InPlaceActive)
    {
        OLEINPLACEFRAMEINFO Info = { sizeof(Info) };
        IOleInPlaceSiteEx *SiteEx = nullptr;
        IOleCommandTarget *Target;
        RECT Position = {}, Clip = {};
        HWND Parent = nullptr;

        hr = Site->CanInPlaceActivate();
        if (hr != S_OK)
            return FAILED(hr) ? hr : E_FAIL;
        if (FAILED(Site->GetWindowContext(&m_Frame, &m_UIWindow, &Position, &Clip, &Info)))
        {
            m_Frame = nullptr;
            m_UIWindow = nullptr;
        }
        else
        {
            m_FrameInfo = Info;
            if (!Rect)
                m_Rect = Position;
        }
        if (Rect)
            m_Rect = *Rect;
        Site->GetWindow(&Parent);
        m_ActiveSite = Site;
        m_ActiveSite->AddRef();
        LockContainer(true);
        SetParent(m_View, Parent ? Parent : m_Parking);
        SetWindowPos(m_View, HWND_TOP, m_Rect.left, m_Rect.top, m_Rect.right - m_Rect.left, m_Rect.bottom - m_Rect.top,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (!m_WindowCreated)
        {
            m_WindowCreated = true;
            SetTimer(m_View, LNTWEB_UPDATE_TIMER, 100, UpdateTimerProc);
        }
        m_InPlaceActive = true;
        NotifyInPlace();
        if (SUCCEEDED(Site->QueryInterface(IID_IOleInPlaceSiteEx, (void **)&SiteEx)) && SiteEx)
        {
            BOOL NoRedraw = FALSE;

            hr = SiteEx->OnInPlaceActivateEx(&NoRedraw, 0);
            SiteEx->Release();
        }
        else
        {
            hr = Site->OnInPlaceActivate();
        }
        if (FAILED(hr))
        {
            m_InPlaceActive = false;
            NotifyInPlace();
            ShowWindow(m_View, SW_HIDE);
            SetParent(m_View, m_Parking);
            ReleaseSite();
            return hr;
        }
        Target = ClientCommandTarget();
        if (Target)
        {
            SetStatusText(nullptr);
            SetProgress(Target);
            Target->Release();
        }
        if (!m_RequestUIActivate && SUCCEEDED(Site->QueryInterface(IID_IOleInPlaceSiteEx, (void **)&SiteEx)) && SiteEx)
        {
            SiteEx->RequestUIActivate();
            SiteEx->Release();
        }
        m_WindowActive = true;
    }
    if (UI && !m_UIActive)
    {
        m_Focus = true;
        NotifyFocus();
        UpdateDoc(LNTWEB_UPDATE_UI);
        hr = m_ActiveSite->OnUIActivate();
        if (FAILED(hr))
            return hr;
        if (m_Frame)
            m_Frame->SetActiveObject(static_cast<IOleInPlaceActiveObject *>(this), L"HTML Document");
        if (m_UIHandler)
        {
            hr = m_UIHandler->ShowUI(m_UserMode == UserMode::Edit ? DOCHOSTUITYPE_AUTHOR : DOCHOSTUITYPE_BROWSE,
                                     static_cast<IOleInPlaceActiveObject *>(this),
                                     static_cast<IOleCommandTarget *>(&m_CommandTarget), m_Frame, m_UIWindow);
            if (FAILED(hr))
                m_UIHandler->HideUI();
        }
        if (m_UIWindow)
            m_UIWindow->SetActiveObject(static_cast<IOleInPlaceActiveObject *>(this), L"HTML Document");
        if (m_Frame)
        {
            RECT Borders;

            SetRectEmpty(&Borders);
            m_Frame->SetBorderSpace(&Borders);
        }
        m_UIActive = true;
    }
    return S_OK;
}

STDMETHODIMP
Document::UIDeactivate()
{
    m_Focus = false;
    if (!m_UIActive)
        return S_OK;
    m_UIActive = false;
    if (m_UIWindow)
        m_UIWindow->SetActiveObject(nullptr, nullptr);
    if (m_Frame)
        m_Frame->SetActiveObject(nullptr, nullptr);
    if (m_UIHandler)
        m_UIHandler->HideUI();
    if (m_ActiveSite)
        m_ActiveSite->OnUIDeactivate(FALSE);
    return S_OK;
}

STDMETHODIMP
Document::InPlaceDeactivate()
{
    IOleInPlaceSiteEx *SiteEx = nullptr;

    UIDeactivate();
    m_WindowActive = false;
    if (!m_InPlaceActive)
        return S_OK;
    ShowWindow(m_View, SW_HIDE);
    SetParent(m_View, m_Parking);
    m_Focus = false;
    NotifyFocus();
    m_InPlaceActive = false;
    NotifyInPlace();
    if (m_ActiveSite)
    {
        if (SUCCEEDED(m_ActiveSite->QueryInterface(IID_IOleInPlaceSiteEx, (void **)&SiteEx)) && SiteEx)
        {
            SiteEx->OnInPlaceDeactivateEx(TRUE);
            SiteEx->Release();
        }
        else
        {
            m_ActiveSite->OnInPlaceDeactivate();
        }
    }
    ReleaseSite();
    return S_OK;
}

void
Document::ReleaseSite()
{
    if (m_Frame)
        m_Frame->Release();
    if (m_UIWindow)
        m_UIWindow->Release();
    if (m_ActiveSite)
        m_ActiveSite->Release();
    m_Frame = nullptr;
    m_UIWindow = nullptr;
    m_ActiveSite = nullptr;
}

STDMETHODIMP
Document::CreateView(IOleInPlaceSite *Site, IStream *State, DWORD, IOleDocumentView **View)
{
    if (!View)
        return E_POINTER;
    *View = nullptr;
    SetInPlaceSite(Site);
    if (State)
    {
        HRESULT hr = ApplyViewState(State);

        if (FAILED(hr))
            return hr;
    }
    *View = static_cast<IOleDocumentView *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP
Document::GetDocMiscStatus(DWORD *Status)
{
    if (!Status)
        return E_POINTER;
    *Status = DOCMISC_SUPPORTCOMPLEXRECTANGLES;
    return S_OK;
}

STDMETHODIMP
Document::EnumViews(IEnumOleDocumentViews **Views, IOleDocumentView **View)
{
    *Views = nullptr;
    *View = static_cast<IOleDocumentView *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP
Document::SetInPlaceSite(IOleInPlaceSite *Site)
{
    if (Site == m_ViewSite)
        return S_OK;
    if (m_ViewSite)
    {
        if (m_ActiveSite == m_ViewSite)
            InPlaceDeactivate();
        m_ViewSite->Release();
    }
    m_ViewSite = Site;
    if (m_ViewSite)
        m_ViewSite->AddRef();
    m_RequestUIActivate = true;
    return S_OK;
}

STDMETHODIMP
Document::GetInPlaceSite(IOleInPlaceSite **Site)
{
    *Site = m_ViewSite;
    if (m_ViewSite)
        m_ViewSite->AddRef();
    return S_OK;
}

STDMETHODIMP
Document::GetDocument(IUnknown **Unknown)
{
    return QueryInterface(IID_IUnknown, (void **)Unknown);
}

STDMETHODIMP
Document::SetRect(LPRECT Rect)
{
    if (!Rect)
        return E_INVALIDARG;
    m_Rect = *Rect;
    if (m_InPlaceActive)
        SetWindowPos(m_View, nullptr, Rect->left, Rect->top, Rect->right - Rect->left, Rect->bottom - Rect->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    return S_OK;
}

STDMETHODIMP
Document::GetRect(LPRECT Rect)
{
    if (!Rect)
        return E_INVALIDARG;
    *Rect = m_Rect;
    return S_OK;
}

STDMETHODIMP
Document::Show(BOOL Visible)
{
    if (!Visible)
    {
        if (m_InPlaceActive)
            ShowWindow(m_View, SW_HIDE);
        return S_OK;
    }
    if (!m_ViewSite)
        return E_UNEXPECTED;
    if (!m_InPlaceActive)
    {
        HRESULT hr = Activate(m_ViewSite, IsRectEmpty(&m_Rect) ? nullptr : &m_Rect, false);

        if (FAILED(hr))
            return hr;
    }
    UpdateDoc(LNTWEB_UPDATE_UI);
    ShowWindow(m_View, SW_SHOW);
    return S_OK;
}

STDMETHODIMP
Document::UIActivate(BOOL Activate)
{
    if (!m_ViewSite)
    {
        static const IID *const Sites[] = { &IID_IOleInPlaceSiteWindowless, &IID_IOleInPlaceSiteEx, &IID_IOleInPlaceSite };

        if (!m_Site)
            return E_UNEXPECTED;
        for (const IID *Site : Sites)
        {
            if (SUCCEEDED(m_Site->QueryInterface(*Site, (void **)&m_ViewSite)) && m_ViewSite)
                break;
            m_ViewSite = nullptr;
        }
        if (!m_ViewSite)
            return E_NOINTERFACE;
        m_RequestUIActivate = false;
        LockContainer(true);
    }
    if (!Activate)
        return UIDeactivate();
    return this->Activate(m_ViewSite, IsRectEmpty(&m_Rect) ? nullptr : &m_Rect, true);
}

STDMETHODIMP
Document::CloseView(DWORD)
{
    ScriptValue Ignored;

    RunHook("__lntUnload()", Ignored);
    CloseFrame();
    return InPlaceDeactivate();
}

STDMETHODIMP
Document::Clone(IOleInPlaceSite *Site, IOleDocumentView **View)
{
    std::string Text;
    Document *Copy;

    if (!View)
        return E_POINTER;
    *View = nullptr;
    if (FAILED(Markup(Text)))
        Text = m_Html;
    Copy = new (std::nothrow) Document;
    if (!Copy)
        return E_OUTOFMEMORY;
    if (!Copy->Initialize())
    {
        static_cast<IHTMLDocument2 *>(Copy)->Release();
        return E_FAIL;
    }
    if (m_Moniker)
        Copy->SetMoniker(m_Moniker);
    Copy->m_PendingScroll = m_PendingScroll >= 0 ? m_PendingScroll : GetViewScroll(m_View);
    Copy->SetInPlaceSite(Site);
    Copy->SetRect(&m_Rect);
    Copy->BeginLoad(Text.empty() ? std::string(LNTWEB_BLANK) : "<!DOCTYPE html>" + Text, m_Url);
    *View = static_cast<IOleDocumentView *>(Copy);
    return S_OK;
}

STDMETHODIMP
Document::GetWindow(HWND *Window)
{
    if (!Window)
        return E_POINTER;
    *Window = m_InPlaceActive ? m_View : nullptr;
    return m_InPlaceActive ? S_OK : E_FAIL;
}

STDMETHODIMP
Document::SetObjectRects(LPCRECT Position, LPCRECT)
{
    if (!Position)
        return E_INVALIDARG;
    return SetRect((LPRECT)Position);
}

STDMETHODIMP
Document::GetDropTarget(IDropTarget **Target)
{
    IDropTarget *Ours, *Host = nullptr;

    if (!Target)
        return E_POINTER;
    *Target = nullptr;
    Ours = new (std::nothrow) DropTarget(this);
    if (!Ours)
        return E_OUTOFMEMORY;
    if (m_UIHandler && m_UIHandler->GetDropTarget(Ours, &Host) == S_OK && Host)
    {
        Ours->Release();
        *Target = Host;
        return S_OK;
    }
    *Target = Ours;
    return S_OK;
}

STDMETHODIMP
Document::GetClassID(CLSID *Clsid)
{
    if (!Clsid)
        return E_INVALIDARG;
    *Clsid = CLSID_HTMLDocument;
    return S_OK;
}

void
Document::BeginLoad(const std::string &Data, const std::string &Url)
{
    ScriptValue Ignored;

    Trace("load " + std::to_string(Data.size()) + " bytes from " + Url);
    RunHook("__lntUnload()", Ignored);
    ReleasePlugins();
    ReleaseHosts();
    if (m_Node && !m_FrameParent)
    {
        m_Node->Detach();
        m_Node = nullptr;
        if (m_Window)
            m_Window->ResetScriptSite();
    }
    m_Html = DecodeText(Data);
    m_Url = Url;
    m_Pending = true;
    m_Started = true;
    m_Written = false;
    m_EmptyLoad = false;
    SetState(READYSTATE_LOADING);
    PostMessageW(m_Parking, WM_LNTWEB_START, 0, 0);
}

void
Document::NotifyInPlace()
{
    ScriptValue Ignored;

    RunHook(m_InPlaceActive ? "__lntInPlace(true)" : "__lntInPlace(false)", Ignored);
}

static int
FrameParentMode(IHTMLWindow2 *Parent)
{
    IHTMLDocument2 *ParentDocument = nullptr;
    IHTMLDocument6 *ParentDocument6 = nullptr;
    VARIANT Mode;
    int Result = 0;

    if (!Parent || FAILED(Parent->get_document(&ParentDocument)) || !ParentDocument)
        return 0;
    VariantInit(&Mode);
    if (SUCCEEDED(ParentDocument->QueryInterface(IID_IHTMLDocument6, (void **)&ParentDocument6)) && ParentDocument6)
    {
        if (SUCCEEDED(ParentDocument6->get_documentMode(&Mode)) && SUCCEEDED(VariantChangeType(&Mode, &Mode, 0, VT_I4)))
            Result = V_I4(&Mode);
        ParentDocument6->Release();
    }
    VariantClear(&Mode);
    ParentDocument->Release();
    return Result;
}

void
Document::Start()
{
    int ParentMode;

    if (!m_Pending)
        return;
    ParentMode = FrameParentMode(m_FrameParent);
    if (!m_Pending)
        return;
    m_Pending = false;
    m_Info.InPlaceActive = m_InPlaceActive;
    m_Info.DesignMode = m_UserMode == UserMode::Edit;
    m_Info.ParentMode = ParentMode;
    if (!LoadView(m_View, m_Html, m_Url, true, m_Info))
    {
        SetState(READYSTATE_INTERACTIVE);
        SetState(READYSTATE_COMPLETE);
    }
}

STDMETHODIMP
Document::Save(LPSTREAM Stream, BOOL)
{
    std::string Text;
    ULONG Written;
    HRESULT hr;

    if (!Stream)
        return E_INVALIDARG;
    hr = Markup(Text);
    if (FAILED(hr))
        return hr;
    hr = Stream->Write(Text.data(), (ULONG)Text.size(), &Written);
    if (SUCCEEDED(hr) && Written != Text.size())
        hr = STG_E_MEDIUMFULL;
    return hr;
}

STDMETHODIMP
Document::InitNew()
{
    IMoniker *Blank = nullptr;
    HRESULT hr = CreateURLMoniker(nullptr, L"about:blank", &Blank);

    if (FAILED(hr))
        return hr;
    PrepareForBinding(Blank, "about:blank");
    Blank->Release();
    QueryPendingUrl();
    SetState(READYSTATE_LOADING);
    LockContainer(true);
    QueueDownload(L"about:blank", false);
    BeginLoad(LNTWEB_BLANK, "about:blank");
    m_EmptyLoad = true;
    return S_OK;
}

HRESULT
Document::SetBlankMoniker()
{
    IMoniker *Blank = nullptr;
    HRESULT hr = CreateURLMoniker(nullptr, L"about:blank", &Blank);
    if (FAILED(hr))
        return hr;
    SetMoniker(Blank);
    Blank->Release();
    LockContainer(true);
    return S_OK;
}

void
Document::LockContainer(bool Lock)
{
    IOleContainer *Container = nullptr;

    if (!m_Site || m_ContainerLocked == Lock)
        return;
    if (FAILED(m_Site->GetContainer(&Container)) || !Container)
        return;
    Container->LockContainer(Lock);
    Container->Release();
    m_ContainerLocked = Lock;
}

void
Document::SetMoniker(IMoniker *Moniker)
{
    assert(Moniker);
    Moniker->AddRef();
    if (m_Moniker)
        m_Moniker->Release();
    m_Moniker = Moniker;
}

STDMETHODIMP
Document::Load(LPSTREAM Stream)
{
    IMoniker *Blank = nullptr;
    HRESULT hr;

    if (!Stream)
        return E_INVALIDARG;
    hr = CreateURLMoniker(nullptr, L"about:blank", &Blank);
    if (FAILED(hr))
        return hr;
    m_Info = DocumentInfo();
    m_Info.MimeName = MimeDisplayName(L"text/html");
    m_HistoryLoad = false;
    PrepareForBinding(Blank, "about:blank");
    Blank->Release();
    m_StreamLoad = true;
    QueryPendingUrl();
    SetState(READYSTATE_LOADING);
    LockContainer(true);
    QueueDownload(L"about:blank", true);
    BeginLoad(ReadStream(Stream), "about:blank");
    return S_OK;
}

void
Document::TakeClientSite(IBindCtx *Bind)
{
    IUnknown *Param = nullptr;
    IOleClientSite *Site = nullptr;

    if (!Bind)
        return;
    if (SUCCEEDED(Bind->GetObjectParam((LPOLESTR)SZ_HTML_CLIENTSITE_OBJECTPARAM, &Param)) && Param)
    {
        if (SUCCEEDED(Param->QueryInterface(IID_IOleClientSite, (void **)&Site)) && Site)
        {
            SetClientSite(Site);
            Site->Release();
        }
        Param->Release();
    }
}

STDMETHODIMP
Document::Load(BOOL, IMoniker *Moniker, LPBC Bind, DWORD)
{
    IMoniker *Mhtml = nullptr;
    IUnknown *Object = nullptr;
    HRESULT hr;

    if (!Moniker)
        return E_INVALIDARG;
    TakeClientSite(Bind);
    if (!m_Mhtml)
        return LoadMoniker(Moniker, Bind);
    hr = MimeOleObjectFromMoniker((BINDF)0, Moniker, Bind, IID_IUnknown, (void **)&Object, &Mhtml);
    if (FAILED(hr))
        return hr;
    assert(Mhtml);
    if (Object)
        Object->Release();
    hr = LoadMoniker(Mhtml, nullptr);
    Mhtml->Release();
    return hr;
}

HRESULT
Document::LoadMoniker(IMoniker *Moniker, LPBC Bind)
{
    IBindCtx *Context = Bind;
    IBindStatusCallback *Previous = nullptr;
    LoadCallback *Callback;
    LPOLESTR Name = nullptr;
    IStream *Stream = nullptr;
    HRESULT hr;

    assert(Moniker);
    if (Context)
        Context->AddRef();
    else if (FAILED(hr = CreateBindCtx(0, &Context)))
        return hr;
    hr = Moniker->GetDisplayName(Context, nullptr, &Name);
    if (FAILED(hr))
    {
        Trace("moniker GetDisplayName failed");
        Context->Release();
        return hr;
    }
    std::string Url = WideToUtf8(Name);
    StopLoading();
    m_Info = DocumentInfo();
    m_Info.MimeName = MimeDisplayName(L"text/html");
    m_Info.Referrer = std::move(m_NextReferrer);
    m_NextReferrer.clear();
    m_Info.NavigationType = m_NextNavigationType;
    m_NextNavigationType = 0;
    if (m_BindMode == BindMode::Navigated)
    {
        m_Update &= ~LNTWEB_UPDATE_UI;
        m_StreamLoad = false;
        DropNavigation();
        Moniker->AddRef();
        m_CommitMoniker = Moniker;
        m_CommitUrl = Url;
        m_State = READYSTATE_UNINITIALIZED;
    }
    else
    {
        if (m_BindMode == BindMode::Refresh)
        {
            m_State = READYSTATE_UNINITIALIZED;
            ExecDocView37();
        }
        PrepareForBinding(Moniker, Url);
        if (m_BindMode == BindMode::Load)
        {
            CallDocView84();
            QueryPendingUrl();
        }
    }
    m_NavigatedLoad = m_BindMode != BindMode::Load;
    if (m_BindMode != BindMode::Navigated)
        m_HistoryLoad = false;
    m_RefreshLoad = m_BindMode == BindMode::Refresh;
    if (m_BindMode != BindMode::Load && !m_AddressUrl.empty())
    {
        Url = m_AddressUrl;
        if (m_CommitMoniker)
            m_CommitUrl = Url;
        else
            m_Url = Url;
    }
    m_AddressUrl.clear();
    SetState(READYSTATE_LOADING);
    LockContainer(true);
    QueueDownload(Name, true);
    Callback = new (std::nothrow) LoadCallback(this, Url);
    if (!Callback)
    {
        CoTaskMemFree(Name);
        Context->Release();
        return E_OUTOFMEMORY;
    }
    hr = RegisterBindStatusCallback(Context, Callback, &Previous, 0);
    if (SUCCEEDED(hr))
    {
        Callback->Chain(Previous);
        if (Previous)
            Previous->Release();
    }
    if (m_NextPost)
    {
        Callback->SetPost(std::move(m_NextBody), std::move(m_NextContentType));
        m_NextPost = false;
    }
    m_Loading = Callback;
    Callback->AddRef();
    hr = Moniker->BindToStorage(Context, nullptr, IID_IStream, (void **)&Stream);
    if (SUCCEEDED(hr) && Stream)
    {
        if (m_Loading == Callback)
        {
            std::string Data = ReadStream(Stream);

            Callback->Abort();
            LoadFinished(Callback, S_OK, Data, Url);
        }
        Stream->Release();
    }
    else if (FAILED(hr))
    {
        Trace("BindToStorage of " + Url + " failed: " + std::to_string(hr));
        if (m_Loading == Callback)
        {
            hr = URLOpenBlockingStreamW(nullptr, Name, &Stream, 0, nullptr);
            if (SUCCEEDED(hr))
            {
                std::string Data = ReadStream(Stream);

                Stream->Release();
                Callback->Abort();
                LoadFinished(Callback, S_OK, Data, Url);
            }
            else
            {
                StopLoading();
            }
        }
    }
    else
    {
        hr = S_OK;
    }
    RevokeBindStatusCallback(Context, Callback);
    Callback->Release();
    CoTaskMemFree(Name);
    Context->Release();
    return FAILED(hr) ? hr : S_OK;
}

STDMETHODIMP
Document::GetCurMoniker(IMoniker **Moniker)
{
    if (!Moniker)
        return E_POINTER;
    if (!m_Moniker)
        return E_UNEXPECTED;
    m_Moniker->AddRef();
    *Moniker = m_Moniker;
    return S_OK;
}

STDMETHODIMP
Document::EnumConnectionPoints(IEnumConnectionPoints **Points)
{
    Trace("EnumConnectionPoints");
    if (!Points)
        return E_POINTER;
    *Points = new (std::nothrow) lntweb::EnumConnectionPoints(
        { &m_DispatchPoint, &m_NotifyPoint, &m_EventsPoint, &m_Events2Point });
    return *Points ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
Document::FindConnectionPoint(REFIID Iid, IConnectionPoint **Point)
{
    if (!Point)
        return E_POINTER;
    *Point = nullptr;
    for (ConnectionPoint *Candidate : { &m_DispatchPoint, &m_NotifyPoint, &m_EventsPoint, &m_Events2Point })
    {
        if (IsEqualIID(Iid, Candidate->Iid()))
        {
            Trace("FindConnectionPoint " + GuidText(Iid));
            if (Candidate == &m_EventsPoint || Candidate == &m_Events2Point || Candidate == &m_DispatchPoint)
            {
                ScriptValue Ignored;

                Evaluate("__lntSinkListen(0)", Ignored);
            }
            *Point = Candidate;
            AddRef();
            return S_OK;
        }
    }
    Trace("FindConnectionPoint miss " + GuidText(Iid));
    return CONNECT_E_NOCONNECTION;
}

ViewObject::~ViewObject()
{
    if (m_Sink)
        m_Sink->Release();
    if (m_Frozen)
        DeleteObject(m_Frozen);
}

STDMETHODIMP
ViewObject::QueryInterface(REFIID Iid, void **Object)
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(Iid, Object);
}

STDMETHODIMP_(ULONG)
ViewObject::AddRef()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

STDMETHODIMP_(ULONG)
ViewObject::Release()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

STDMETHODIMP
ViewObject::Draw(DWORD Aspect, LONG, void *, DVTARGETDEVICE *, HDC, HDC Dc, LPCRECTL Bounds, LPCRECTL,
                 BOOL(STDMETHODCALLTYPE *)(ULONG_PTR), ULONG_PTR)
{
    if (Aspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    if (!Dc || !Bounds)
        return E_INVALIDARG;
    RECT Area = { (LONG)Bounds->left, (LONG)Bounds->top, (LONG)Bounds->right, (LONG)Bounds->bottom };
    if (!DrawFrozen(Dc, Area))
        m_Owner->Draw(Dc, Area);
    return S_OK;
}

STDMETHODIMP
ViewObject::GetColorSet(DWORD, LONG, void *, DVTARGETDEVICE *, HDC, LOGPALETTE **ColorSet)
{
    const LOGPALETTE *Palette;

    if (!ColorSet)
        return E_INVALIDARG;
    *ColorSet = nullptr;
    Palette = m_Owner->Palette();
    if (!Palette)
        return S_FALSE;
    size_t Size = FIELD_OFFSET(LOGPALETTE, palPalEntry) + Palette->palNumEntries * sizeof(PALETTEENTRY);
    *ColorSet = (LOGPALETTE *)CoTaskMemAlloc(Size);
    if (!*ColorSet)
        return E_OUTOFMEMORY;
    memcpy(*ColorSet, Palette, Size);
    return S_OK;
}

STDMETHODIMP
ViewObject::SetAdvise(DWORD Aspects, DWORD Flags, IAdviseSink *Sink)
{
    if (Sink)
        Sink->AddRef();
    if (m_Sink)
        m_Sink->Release();
    m_Sink = Sink;
    m_Aspects = Aspects;
    m_Flags = Flags;
    return S_OK;
}

STDMETHODIMP
ViewObject::GetAdvise(DWORD *Aspects, DWORD *Flags, IAdviseSink **Sink)
{
    if (Aspects)
        *Aspects = m_Aspects;
    if (Flags)
        *Flags = m_Flags;
    if (Sink)
    {
        *Sink = m_Sink;
        if (m_Sink)
            m_Sink->AddRef();
    }
    return S_OK;
}

STDMETHODIMP
ViewObject::GetExtent(DWORD Aspect, LONG, DVTARGETDEVICE *, LPSIZEL Size)
{
    if (!Size || Aspect != DVASPECT_CONTENT)
        return E_INVALIDARG;
    *Size = m_Owner->Extent();
    return S_OK;
}

STDMETHODIMP
ViewObject::GetRect(DWORD Aspect, LPRECTL Rect)
{
    if (!Rect)
        return E_INVALIDARG;
    if (Aspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    SIZEL Extent = m_Owner->Extent();
    Rect->left = 0;
    Rect->top = 0;
    Rect->right = Extent.cx;
    Rect->bottom = Extent.cy;
    return S_OK;
}

STDMETHODIMP
ViewObject::GetViewStatus(DWORD *Status)
{
    if (!Status)
        return E_INVALIDARG;
    *Status = VIEWSTATUS_OPAQUE;
    return S_OK;
}

STDMETHODIMP
ViewObject::QueryHitPoint(DWORD Aspect, LPCRECT Bounds, POINT Location, LONG, DWORD *Result)
{
    if (!Bounds || !Result)
        return E_INVALIDARG;
    if (Aspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    *Result = PtInRect(Bounds, Location) ? HITRESULT_HIT : HITRESULT_OUTSIDE;
    return S_OK;
}

STDMETHODIMP
ViewObject::QueryHitRect(DWORD Aspect, LPCRECT Bounds, LPCRECT Location, LONG, DWORD *Result)
{
    RECT Overlap;

    if (!Bounds || !Location || !Result)
        return E_INVALIDARG;
    if (Aspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    *Result = IntersectRect(&Overlap, Bounds, Location) ? HITRESULT_HIT : HITRESULT_OUTSIDE;
    return S_OK;
}

ObjectWithSite::~ObjectWithSite()
{
    if (m_Site)
        m_Site->Release();
}

STDMETHODIMP
ObjectWithSite::QueryInterface(REFIID Iid, void **Object)
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(Iid, Object);
}

STDMETHODIMP_(ULONG)
ObjectWithSite::AddRef()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

STDMETHODIMP_(ULONG)
ObjectWithSite::Release()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

STDMETHODIMP
ObjectWithSite::SetSite(IUnknown *Site)
{
    if (Site)
        Site->AddRef();
    if (m_Site)
        m_Site->Release();
    m_Site = Site;
    return S_OK;
}

STDMETHODIMP
ObjectWithSite::GetSite(REFIID Iid, void **Site)
{
    if (!Site)
        return E_INVALIDARG;
    *Site = nullptr;
    if (!m_Site)
        return E_FAIL;
    return m_Site->QueryInterface(Iid, Site);
}

ConnectionPoint::~ConnectionPoint()
{
    for (IUnknown *Sink : m_Sinks)
    {
        if (Sink)
            Sink->Release();
    }
}

bool
ConnectionPoint::Fire(DISPID Id, IDispatch *Argument)
{
    VARIANT Value;
    DISPPARAMS Params = {};

    if (Argument)
    {
        VariantInit(&Value);
        V_VT(&Value) = VT_DISPATCH;
        V_DISPATCH(&Value) = Argument;
        Params.rgvarg = &Value;
        Params.cArgs = 1;
    }
    return FireParams(Id, &Params);
}

bool
ConnectionPoint::FireParams(DISPID Id, DISPPARAMS *Params)
{
    bool Cancel = false;

    assert(Params && (Params->cArgs == 0 || Params->rgvarg));
    for (IUnknown *Sink : Sinks())
    {
        VARIANT Result;
        EXCEPINFO Exception = {};
        UINT ArgumentError = 0;

        VariantInit(&Result);
        static_cast<IDispatch *>(Sink)->Invoke(Id, IID_NULL, LOCALE_SYSTEM_DEFAULT, DISPATCH_METHOD, Params, &Result,
                                               &Exception, &ArgumentError);
        if (V_VT(&Result) == VT_BOOL && V_BOOL(&Result) == VARIANT_FALSE)
            Cancel = true;
        VariantClear(&Result);
        SysFreeString(Exception.bstrSource);
        SysFreeString(Exception.bstrDescription);
        SysFreeString(Exception.bstrHelpFile);
        Sink->Release();
    }
    return Cancel;
}

std::vector<IUnknown *>
ConnectionPoint::Sinks() const
{
    std::vector<IUnknown *> Result;

    for (IUnknown *Sink : m_Sinks)
    {
        if (Sink)
        {
            Sink->AddRef();
            Result.push_back(Sink);
        }
    }
    return Result;
}

EnumConnections::EnumConnections(const std::vector<CONNECTDATA> &Items, size_t Position)
    : m_Items(Items), m_Position(Position)
{
    for (CONNECTDATA &Item : m_Items)
        Item.pUnk->AddRef();
}

EnumConnections::~EnumConnections()
{
    for (CONNECTDATA &Item : m_Items)
        Item.pUnk->Release();
}

STDMETHODIMP
EnumConnections::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IEnumConnections))
        return E_NOINTERFACE;
    *Object = static_cast<IEnumConnections *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
EnumConnections::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
EnumConnections::Next(ULONG Count, CONNECTDATA *Items, ULONG *Fetched)
{
    ULONG Done = 0;

    if (!Items || (Count > 1 && !Fetched))
        return E_POINTER;
    while (Done < Count && m_Position < m_Items.size())
    {
        Items[Done] = m_Items[m_Position++];
        Items[Done].pUnk->AddRef();
        Done++;
    }
    if (Fetched)
        *Fetched = Done;
    return Done == Count ? S_OK : S_FALSE;
}

STDMETHODIMP
EnumConnections::Skip(ULONG Count)
{
    if (Count > m_Items.size() - m_Position)
    {
        m_Position = m_Items.size();
        return S_FALSE;
    }
    m_Position += Count;
    return S_OK;
}

STDMETHODIMP
EnumConnections::Reset()
{
    m_Position = 0;
    return S_OK;
}

STDMETHODIMP
EnumConnections::Clone(IEnumConnections **Clone)
{
    if (!Clone)
        return E_POINTER;
    *Clone = new (std::nothrow) EnumConnections(m_Items, m_Position);
    return *Clone ? S_OK : E_OUTOFMEMORY;
}

EnumConnectionPoints::EnumConnectionPoints(const std::vector<IConnectionPoint *> &Items, size_t Position)
    : m_Items(Items), m_Position(Position)
{
    for (IConnectionPoint *Item : m_Items)
        Item->AddRef();
}

EnumConnectionPoints::~EnumConnectionPoints()
{
    for (IConnectionPoint *Item : m_Items)
        Item->Release();
}

STDMETHODIMP
EnumConnectionPoints::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IEnumConnectionPoints))
        return E_NOINTERFACE;
    *Object = static_cast<IEnumConnectionPoints *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
EnumConnectionPoints::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
EnumConnectionPoints::Next(ULONG Count, IConnectionPoint **Items, ULONG *Fetched)
{
    ULONG Done = 0;

    if (!Items || (Count > 1 && !Fetched))
        return E_POINTER;
    while (Done < Count && m_Position < m_Items.size())
    {
        Items[Done] = m_Items[m_Position++];
        Items[Done]->AddRef();
        Done++;
    }
    if (Fetched)
        *Fetched = Done;
    return Done == Count ? S_OK : S_FALSE;
}

STDMETHODIMP
EnumConnectionPoints::Skip(ULONG Count)
{
    if (Count > m_Items.size() - m_Position)
    {
        m_Position = m_Items.size();
        return S_FALSE;
    }
    m_Position += Count;
    return S_OK;
}

STDMETHODIMP
EnumConnectionPoints::Reset()
{
    m_Position = 0;
    return S_OK;
}

STDMETHODIMP
EnumConnectionPoints::Clone(IEnumConnectionPoints **Clone)
{
    if (!Clone)
        return E_POINTER;
    *Clone = new (std::nothrow) EnumConnectionPoints(m_Items, m_Position);
    return *Clone ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
ConnectionPoint::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IConnectionPoint))
        return E_NOINTERFACE;
    *Object = static_cast<IConnectionPoint *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
ConnectionPoint::AddRef()
{
    return m_Owner->AddRef();
}

STDMETHODIMP_(ULONG)
ConnectionPoint::Release()
{
    return m_Owner->Release();
}

STDMETHODIMP
ConnectionPoint::GetConnectionInterface(IID *Iid)
{
    if (!Iid)
        return E_POINTER;
    *Iid = m_Iid;
    return S_OK;
}

STDMETHODIMP
ConnectionPoint::GetConnectionPointContainer(IConnectionPointContainer **Container)
{
    if (!Container)
        return E_POINTER;
    return m_Owner->QueryInterface(IID_IConnectionPointContainer, (void **)Container);
}

STDMETHODIMP
ConnectionPoint::Advise(IUnknown *Sink, DWORD *Cookie)
{
    IUnknown *Found = nullptr;
    HRESULT hr;
    size_t Index;

    if (!Sink)
    {
        Trace("Advise " + GuidText(m_Iid) + " without a sink");
        return E_POINTER;
    }
    hr = Sink->QueryInterface(m_Iid, (void **)&Found);
    if (FAILED(hr) && !IsEqualIID(m_Iid, IID_IPropertyNotifySink))
        hr = Sink->QueryInterface(IID_IDispatch, (void **)&Found);
    if (FAILED(hr) || !Found)
    {
        Trace("Advise " + GuidText(m_Iid) + " cannot connect");
        return CONNECT_E_CANNOTCONNECT;
    }
    for (Index = 0; Index < m_Sinks.size() && m_Sinks[Index]; Index++)
        ;
    if (Index == m_Sinks.size())
        m_Sinks.push_back(Found);
    else
        m_Sinks[Index] = Found;
    if (Cookie)
        *Cookie = (DWORD)(Index + 1);
    Trace("Advise " + GuidText(m_Iid) + " cookie " + std::to_string(Index + 1));
    return S_OK;
}

STDMETHODIMP
ConnectionPoint::Unadvise(DWORD Cookie)
{
    if (!Cookie || Cookie > m_Sinks.size() || !m_Sinks[Cookie - 1])
    {
        Trace("Unadvise " + GuidText(m_Iid) + " no connection " + std::to_string(Cookie));
        return CONNECT_E_NOCONNECTION;
    }
    IUnknown *Sink = m_Sinks[Cookie - 1];
    m_Sinks[Cookie - 1] = nullptr;
    Sink->Release();
    Trace("Unadvise " + GuidText(m_Iid) + " cookie " + std::to_string(Cookie));
    return S_OK;
}

STDMETHODIMP
ConnectionPoint::EnumConnections(IEnumConnections **Connections)
{
    std::vector<CONNECTDATA> Items;

    if (!Connections)
        return E_POINTER;
    for (size_t Index = 0; Index < m_Sinks.size(); Index++)
    {
        if (m_Sinks[Index])
            Items.push_back({ m_Sinks[Index], (DWORD)(Index + 1) });
    }
    *Connections = new (std::nothrow) lntweb::EnumConnections(Items);
    return *Connections ? S_OK : E_OUTOFMEMORY;
}

void
Document::NotifyChanged(DISPID Id)
{
    AddRef();
    for (IUnknown *Sink : m_NotifyPoint.Sinks())
    {
        static_cast<IPropertyNotifySink *>(Sink)->OnChanged(Id);
        Sink->Release();
    }
    Release();
}

void
Document::SetState(READYSTATE State)
{
    if (State == m_State)
        return;
    Trace("ready state " + std::to_string((int)State) + " for " + m_Url);
    AddRef();
    if (State == READYSTATE_COMPLETE && m_State < READYSTATE_INTERACTIVE && !m_Written)
        SetState(READYSTATE_INTERACTIVE);
    if (State == READYSTATE_INTERACTIVE && m_State < READYSTATE_INTERACTIVE)
        ParseComplete();
    else if (State == READYSTATE_COMPLETE && m_State == READYSTATE_INTERACTIVE)
        DocObjLoad();
    m_State = State;
    if (State == READYSTATE_INTERACTIVE && m_ScriptHost)
        m_ScriptHost->ConnectScripts();
    if (State == READYSTATE_INTERACTIVE || State == READYSTATE_COMPLETE)
    {
        ScriptValue Ignored;

        RunHook(State == READYSTATE_INTERACTIVE ? "__lntTiming('interactive')" : "__lntTiming('complete')", Ignored);
    }
    if (State != READYSTATE_INTERACTIVE || !m_EmptyLoad)
    {
        Raise([this]() {
            m_DispatchPoint.Fire(DISPID_HTMLDOCUMENTEVENTS_ONREADYSTATECHANGE, nullptr);
            FireEvent(m_EventsPoint, m_Events2Point, DISPID_HTMLDOCUMENTEVENTS_ONREADYSTATECHANGE, "readystatechange");
        });
    }
    const char *Hook = State == READYSTATE_LOADING ? "__lntDocumentState('loading')"
                     : State == READYSTATE_INTERACTIVE ? "__lntDocumentState('interactive')"
                     : State == READYSTATE_COMPLETE ? "__lntDocumentState('complete')" : nullptr;
    ScriptValue Fired;

    /* a frame document hears its readystatechange before its frame element does */
    if (Hook && m_FrameParent)
        RunHook(Hook, Fired);
    NotifyChanged(DISPID_READYSTATE);
    if (State == READYSTATE_COMPLETE)
    {
        if (m_PendingScroll >= 0)
            PostMessageW(m_Parking, WM_LNTWEB_SCROLLTO, (WPARAM)m_PendingScroll, 0);
        LoadCompleted();
        Raise([this]() {
            if (m_Window)
                m_Window->FireLoad();
        });
    }
    if (Hook && !m_FrameParent)
        RunHook(Hook, Fired);
    Release();
}

void
Document::ScriptFailed(const ScriptError &Error)
{
    IOleCommandTarget *Target = nullptr;
    VARIANT In, Out;
    HRESULT hr;

    AddRef();
    Trace("script error: " + Error.Message + " at " + Error.Source + ":" + std::to_string(Error.Line));
    if (m_Window)
        m_Window->FireError(Error.Message, Error.Source == "<host>" ? std::wstring() : Utf8ToWide(m_Url), Error.Line);
    if (m_Site && SUCCEEDED(m_Site->QueryInterface(IID_IOleCommandTarget, (void **)&Target)) && Target)
    {
        VariantInit(&In);
        VariantInit(&Out);
        V_VT(&In) = VT_UNKNOWN;
        V_UNKNOWN(&In) = static_cast<IHTMLDocument2 *>(this);
        hr = Target->Exec(&CGID_DocHostCommandHandler, OLECMDID_SHOWSCRIPTERROR, OLECMDEXECOPT_DODEFAULT, &In, &Out);
        if (FAILED(hr))
            Trace("the host did not handle the script error: " + std::to_string(hr));
        VariantClear(&Out);
        Target->Release();
    }
    Release();
}

void
Document::StateChanged(const std::string &State)
{
    if (State == "title")
    {
        if (!m_HistoryLoad)
            NotifyChanged(DISPID_IHTMLDOCUMENT2_TITLE);
    }
    else if (State == "written")
        PostMessageW(m_Parking, WM_LNTWEB_WRITTEN, 0, 0);
    else if (State == "loading")
    {
        m_Written = true;
        SetState(READYSTATE_LOADING);
    }
    else if (State == "interactive" && m_State < READYSTATE_INTERACTIVE)
        SetState(READYSTATE_INTERACTIVE);
    else if (State == "complete")
        SetState(READYSTATE_COMPLETE);
    else if (State == "designmode")
        PostMessageW(m_Parking, WM_LNTWEB_DESIGNMODE, 0, 0);
    else if (State == "reload")
        Refresh(0, nullptr, nullptr, false);
    else if (State == "started" && m_FrameParent && m_State == READYSTATE_LOADING)
        NotifyChanged(DISPID_READYSTATE);
}

HRESULT
Document::SetupEditMode()
{
    IOleCommandTarget *Target;
    IMoniker *Moniker = nullptr;
    HRESULT hr;

    if (m_UserMode == UserMode::Edit)
        return S_OK;
    m_UserMode = UserMode::Edit;
    if (m_Moniker)
    {
        CLSID Clsid = IID_NULL;

        /* TODO: save the edited document through the moniker class before it is reloaded */
        m_Moniker->GetClassID(&Clsid);
    }
    if (m_Frame)
        m_Frame->SetStatusText(nullptr);
    m_State = READYSTATE_UNINITIALIZED;
    Target = ClientCommandTarget();
    if (Target)
    {
        VARIANT Value;

        V_VT(&Value) = VT_I4;
        V_I4(&Value) = 0;
        Target->Exec(&CGID_ShellDocView, 37, 0, &Value, nullptr);
        Target->Release();
    }
    if (m_UIHandler)
    {
        DOCHOSTUIINFO Info = {};

        Info.cbSize = sizeof(Info);
        if (SUCCEEDED(m_UIHandler->GetHostInfo(&Info)))
        {
            CoTaskMemFree(Info.pchHostCss);
            CoTaskMemFree(Info.pchHostNS);
        }
    }
    if (m_Moniker)
    {
        Moniker = m_Moniker;
        Moniker->AddRef();
    }
    else if (FAILED(hr = CreateURLMoniker(nullptr, L"about:blank", &Moniker)))
    {
        return hr;
    }
    assert(Moniker);
    m_NextNavigationType = 1;
    hr = LoadMoniker(Moniker, nullptr);
    Moniker->Release();
    if (FAILED(hr))
        return hr;
    UpdateDoc(LNTWEB_UPDATE_UI);
    if (m_UIActive)
    {
        RECT Borders;

        if (m_UIWindow)
            m_UIWindow->SetActiveObject(nullptr, nullptr);
        if (m_UIHandler)
        {
            m_UIHandler->HideUI();
            m_UIHandler->ShowUI(DOCHOSTUITYPE_AUTHOR, static_cast<IOleInPlaceActiveObject *>(this),
                                static_cast<IOleCommandTarget *>(&m_CommandTarget), m_Frame, m_UIWindow);
        }
        if (m_UIWindow)
            m_UIWindow->SetActiveObject(static_cast<IOleInPlaceActiveObject *>(this), L"HTML Document");
        SetRectEmpty(&Borders);
        if (m_Frame)
            m_Frame->SetBorderSpace(&Borders);
    }
    return S_OK;
}

HRESULT
Document::EnterDesignMode()
{
    HRESULT hr;

    AddRef();
    if (m_UserMode != UserMode::Edit)
    {
        NotifyChanged(1005);
        if (m_DocObjectService)
        {
            IHTMLElement *Active = nullptr;

            if (SUCCEEDED(static_cast<IHTMLDocument2 *>(this)->get_activeElement(&Active)))
            {
                m_DocObjectService->ActiveElementChanged(Active);
                if (Active)
                    Active->Release();
            }
        }
    }
    if (m_StreamLoad)
    {
        /* FIXME: a document loaded from a stream switches in place; whether Windows reloads it is unverified */
        m_UserMode = UserMode::Edit;
        UpdateDoc(LNTWEB_UPDATE_UI);
        hr = S_OK;
    }
    else
    {
        hr = SetupEditMode();
    }
    if (SUCCEEDED(hr))
        NotifyChanged(DISPID_IHTMLDOCUMENT2_DESIGNMODE);
    Release();
    return hr;
}

STDMETHODIMP
Document::put_designMode(BSTR Value)
{
    HRESULT hr;

    if (!Value || _wcsicmp(Value, L"on"))
        return BridgeImplIHTMLDocument2::put_designMode(Value);
    if (!m_StreamLoad)
        return EnterDesignMode();
    hr = BridgeImplIHTMLDocument2::put_designMode(Value);
    if (FAILED(hr))
        return hr;
    return EnterDesignMode();
}

STDMETHODIMP
NavigateCallback::GetBindInfo(DWORD *Flags, BINDINFO *Info)
{
    ULONG Size;

    if (!Flags || !Info)
        return E_INVALIDARG;
    Size = Info->cbSize;
    ZeroMemory(Info, Size);
    Info->cbSize = Size;
    *Flags = 0;
    if (m_Body.empty() && m_ContentType.empty())
    {
        Info->dwBindVerb = BINDVERB_GET;
        return S_OK;
    }
    Info->dwBindVerb = BINDVERB_POST;
    Info->stgmedData.tymed = TYMED_HGLOBAL;
    Info->stgmedData.hGlobal = GlobalAlloc(GMEM_FIXED, m_Body.size() ? m_Body.size() : 1);
    if (!Info->stgmedData.hGlobal)
        return E_OUTOFMEMORY;
    CopyMemory(Info->stgmedData.hGlobal, m_Body.data(), m_Body.size());
    Info->cbstgmedData = (DWORD)m_Body.size();
    return S_OK;
}

STDMETHODIMP
NavigateCallback::BeginningTransaction(LPCWSTR, LPCWSTR, DWORD, LPWSTR *Additional)
{
    std::wstring Header;

    if (!Additional)
        return E_INVALIDARG;
    *Additional = nullptr;
    if (m_ContentType.empty())
        return S_OK;
    Header = L"Content-Type: " + Utf8ToWide(m_ContentType) + L"\r\n";
    *Additional = (LPWSTR)CoTaskMemAlloc((Header.size() + 1) * sizeof(WCHAR));
    if (!*Additional)
        return E_OUTOFMEMORY;
    CopyMemory(*Additional, Header.c_str(), (Header.size() + 1) * sizeof(WCHAR));
    return S_OK;
}

VOID CALLBACK
Document::NavigateThunk(PVOID Context, PCSTR Url, PCSTR Body, SIZE_T BodyLength, PCSTR ContentType)
{
    Document *Self = (Document *)Context;

    Self->Navigate(Url, Body ? std::string(Body, BodyLength) : std::string(),
                   ContentType ? std::string(ContentType) : std::string(), Body != nullptr);
}

void
Document::Navigate(const std::string &Url, std::string &&Body, std::string &&ContentType, bool Post)
{
    NavigateCallback *Callback = nullptr;
    IServiceProvider *Services = nullptr;
    IHlinkFrame *Frame = nullptr;
    IMoniker *Moniker = nullptr;
    IHlink *Link = nullptr;
    IBindCtx *Context = nullptr;
    std::wstring Target = Utf8ToWide(Url);
    HRESULT hr;

    AddRef();
    Trace("navigate " + Url);
    hr = CreateURLMoniker(nullptr, Target.c_str(), &Moniker);
    if (SUCCEEDED(hr) && m_Site && SUCCEEDED(m_Site->QueryInterface(IID_IServiceProvider, (void **)&Services)))
    {
        if (FAILED(Services->QueryService(IID_IHlinkFrame, IID_IHlinkFrame, (void **)&Frame)))
            Frame = nullptr;
        Services->Release();
    }
    if (SUCCEEDED(hr) && Frame)
    {
        if (Post && ContentType.empty())
            ContentType = "application/x-www-form-urlencoded";
        Callback = new (std::nothrow) NavigateCallback(std::move(Body), std::move(ContentType));
        hr = Callback ? HlinkCreateFromMoniker(Moniker, nullptr, nullptr, nullptr, 0, nullptr, IID_IHlink, (void **)&Link)
                      : E_OUTOFMEMORY;
        if (SUCCEEDED(hr))
            hr = CreateBindCtx(0, &Context);
        if (SUCCEEDED(hr))
            hr = Frame->Navigate(0, Context, Callback, Link);
    }
    else if (SUCCEEDED(hr))
    {
        m_NextReferrer = m_Url;
        m_NextPost = Post;
        if (Post)
        {
            m_NextBody = std::move(Body);
            m_NextContentType = ContentType.empty() ? "application/x-www-form-urlencoded" : std::move(ContentType);
        }
        {
            ScriptValue Ignored;

            RunHook("__lntBeforeUnload()", Ignored);
            if (m_View)
                BeforeUnloadViewFrames(m_View);
        }
        hr = LoadMoniker(Moniker, nullptr);
        m_NextPost = false;
        m_NextBody.clear();
        m_NextContentType.clear();
    }
    if (FAILED(hr))
        Trace("navigation to " + Url + " failed: " + std::to_string(hr));
    if (Context)
        Context->Release();
    if (Callback)
        Callback->Release();
    if (Link)
        Link->Release();
    if (Frame)
        Frame->Release();
    if (Moniker)
        Moniker->Release();
    Release();
}

IDispatch *
Document::External()
{
    IDispatch *Found = nullptr;

    if (!m_UIHandler || FAILED(m_UIHandler->GetExternal(&Found)))
        return nullptr;
    return Found;
}

static void
SendStorageEvent(IHTMLWindow2 *Window, IHTMLWindow2 *Origin, const std::wstring &Code, bool Top, int Depth)
{
    IHTMLFramesCollection2 *Frames = nullptr;
    LONG Count = 0;

    if (Depth > 32)
        return;
    if (SUCCEEDED(Window->get_frames(&Frames)) && Frames)
    {
        if (FAILED(Frames->get_length(&Count)))
            Count = 0;
        for (LONG Index = 0; Index < Count; Index++)
        {
            VARIANT Which, Item;
            IHTMLWindow2 *Child = nullptr;

            V_VT(&Which) = VT_I4;
            V_I4(&Which) = Index;
            VariantInit(&Item);
            if (SUCCEEDED(Frames->item(&Which, &Item)) && (V_VT(&Item) == VT_DISPATCH || V_VT(&Item) == VT_UNKNOWN) &&
                V_UNKNOWN(&Item) && SUCCEEDED(V_UNKNOWN(&Item)->QueryInterface(IID_IHTMLWindow2, (void **)&Child)) && Child)
            {
                if (!SameObject(Child, Window))
                    SendStorageEvent(Child, Origin, Code, false, Depth + 1);
                Child->Release();
            }
            VariantClear(&Item);
        }
        Frames->Release();
    }
    if (!SameObject(Window, Origin))
    {
        BSTR Script = SysAllocString((Code + (Top ? L"true)" : L"false)")).c_str());
        BSTR Language = SysAllocString(L"JScript");
        VARIANT Ignored;

        VariantInit(&Ignored);
        if (Script && Language)
            Window->execScript(Script, Language, &Ignored);
        VariantClear(&Ignored);
        SysFreeString(Language);
        SysFreeString(Script);
    }
}

void
Document::BroadcastStorage(const std::string &Code)
{
    IHTMLWindow2 *Self = nullptr, *Top = nullptr;

    if (FAILED(get_parentWindow(&Self)) || !Self)
        return;
    if (FAILED(Self->get_top(&Top)) || !Top)
    {
        Top = Self;
        Top->AddRef();
    }
    SendStorageEvent(Top, Self, Utf8ToWide(Code), true, 0);
    Top->Release();
    Self->Release();
}

bool
Document::NotifyWindowClosing()
{
    IConnectionPointContainer *Container = nullptr;
    IConnectionPoint *Point = nullptr;
    IEnumConnections *Connections = nullptr;
    VARIANT_BOOL Cancel = VARIANT_FALSE;

    if (!m_WebBrowser || FAILED(m_WebBrowser->QueryInterface(IID_IConnectionPointContainer, (void **)&Container)))
        return false;
    if (SUCCEEDED(Container->FindConnectionPoint(DIID_DWebBrowserEvents2, &Point)))
    {
        if (SUCCEEDED(Point->EnumConnections(&Connections)))
        {
            while (!Cancel)
            {
                CONNECTDATA Data = {};
                ULONG Fetched = 0;
                IDispatch *Sink = nullptr;
                VARIANT Arguments[2];
                DISPPARAMS Params = { Arguments, nullptr, 2, 0 };

                if (Connections->Next(1, &Data, &Fetched) != S_OK || !Fetched)
                    break;
                if (!Data.pUnk)
                    continue;
                if (SUCCEEDED(Data.pUnk->QueryInterface(IID_IDispatch, (void **)&Sink)))
                {
                    V_VT(&Arguments[0]) = VT_BYREF | VT_BOOL;
                    V_BOOLREF(&Arguments[0]) = &Cancel;
                    V_VT(&Arguments[1]) = VT_BOOL;
                    V_BOOL(&Arguments[1]) = VARIANT_FALSE;
                    Sink->Invoke(DISPID_WINDOWCLOSING, IID_NULL, 0, DISPATCH_METHOD, &Params, nullptr, nullptr, nullptr);
                    Sink->Release();
                }
                Data.pUnk->Release();
            }
            Connections->Release();
        }
        Point->Release();
    }
    Container->Release();
    return Cancel != VARIANT_FALSE;
}

HRESULT
Document::XmlDocument(const std::string &Text, IDispatch **Result)
{
    const DWORD Safety = INTERFACESAFE_FOR_UNTRUSTED_CALLER | INTERFACESAFE_FOR_UNTRUSTED_DATA |
                         INTERFACE_USES_SECURITY_MANAGER;
    IXMLDOMDocument *Xml = nullptr;
    IObjectSafety *Options = nullptr;
    VARIANT_BOOL Loaded = VARIANT_FALSE;
    BSTR Source;
    HRESULT hr;

    assert(Result);
    *Result = nullptr;
    hr = CoCreateInstance(CLSID_XmlDocument, nullptr, CLSCTX_INPROC_SERVER, IID_IXMLDOMDocument, (void **)&Xml);
    if (FAILED(hr))
    {
        Trace("responseXML: no DOMDocument " + std::to_string(hr));
        return hr;
    }
    Source = ToBstr(Text);
    if (Source)
    {
        if (FAILED(Xml->loadXML(Source, &Loaded)) || Loaded != VARIANT_TRUE)
            Trace("responseXML: response is not XML");
        SysFreeString(Source);
    }
    if (SUCCEEDED(Xml->QueryInterface(IID_IObjectSafety, (void **)&Options)))
    {
        Options->SetInterfaceSafetyOptions(IID_NULL, Safety, Safety);
        Options->Release();
    }
    *Result = Xml;
    return S_OK;
}

void
Document::External(ExternalCall &Call)
{
    IUnknown *Object = nullptr;
    IDispatch *Target = nullptr;
    DISPID Id = DISPID_UNKNOWN;
    HRESULT hr;

    AddRef();
    if (Call.Operation == ExternalOperation::Release)
    {
        ReleaseHost(Call.Target);
        Call.Result = ScriptValue();
        goto Done;
    }
    if (Call.Operation == ExternalOperation::Sink)
    {
        VARIANT Event;
        DISPID Id;

        bool Cancel = false;

        VariantInit(&Event);
        Call.Result = ScriptValue();
        if (!Call.Arguments.empty())
            ToVariant(Call.Arguments[0], &Event);
        if (Call.Target == 0)
        {
            if (SUCCEEDED(BridgeEventId(DIID_HTMLDocumentEvents, Call.Name, &Id)))
            {
                Cancel = m_EventsPoint.Fire(Id, nullptr);
                if (Call.Name != "readystatechange")
                    Cancel = m_DispatchPoint.Fire(Id, nullptr) || Cancel;
            }
            if (V_VT(&Event) == VT_DISPATCH && SUCCEEDED(BridgeEventId(DIID_HTMLDocumentEvents2, Call.Name, &Id)))
                Cancel = m_Events2Point.Fire(Id, V_DISPATCH(&Event)) || Cancel;
        }
        else
        {
            ScriptObject *Found = nullptr;

            AcquireSRWLockExclusive(&m_HostLock);
            auto It = m_Objects.find(Call.Target);
            if (It != m_Objects.end() && It->second->TryAddRef())
                Found = It->second;
            ReleaseSRWLockExclusive(&m_HostLock);
            if (Found)
            {
                Cancel = Found->FireSinks(Call.Name, V_VT(&Event) == VT_DISPATCH ? V_DISPATCH(&Event) : nullptr);
                Found->Release();
            }
        }
        if (Cancel)
        {
            Call.Result.Type = ScriptValue::Kind::Boolean;
            Call.Result.Boolean = false;
        }
        VariantClear(&Event);
        goto Done;
    }
    if (Call.Operation == ExternalOperation::ForeignScript)
    {
        Call.Result = ScriptValue();
        Call.Result.Type = ScriptValue::Kind::Null;
        if (!Call.Arguments.empty() && Call.Arguments[0].Type == ScriptValue::Kind::String)
        {
            if (!m_ScriptHost)
                m_ScriptHost.reset(new (std::nothrow) ScriptHost(this));
            if (m_ScriptHost)
            {
                ULONG Line = Call.Arguments.size() > 1 && Call.Arguments[1].Type == ScriptValue::Kind::Number
                    ? (ULONG)Call.Arguments[1].Number : 0;
                if (Call.Arguments.size() > 2 && Call.Arguments[2].Type == ScriptValue::Kind::Boolean && Call.Arguments[2].Boolean)
                    m_ScriptHost->RunHandler(Utf8ToWide(Call.Name), Utf8ToWide(Call.Arguments[0].Text));
                else
                    m_ScriptHost->RunScriptElement(Utf8ToWide(Call.Name), Utf8ToWide(Call.Arguments[0].Text), Line);
            }
        }
        goto Done;
    }
    if (Call.Operation == ExternalOperation::ForeignGlobal)
    {
        InvokeForeignGlobal(Call);
        goto Done;
    }
    if (Call.Operation == ExternalOperation::StorageEvent)
    {
        BroadcastStorage(Call.Name);
        Call.Result = ScriptValue();
        goto Done;
    }
    if (Call.Operation >= ExternalOperation::Plugin)
    {
        PluginCall(Call);
        goto Done;
    }
    if (Call.Operation == ExternalOperation::WindowClosing)
    {
        Call.Result = ScriptValue();
        Call.Result.Type = ScriptValue::Kind::Boolean;
        Call.Result.Boolean = NotifyWindowClosing();
        goto Done;
    }
    if (Call.Operation == ExternalOperation::XmlDocument)
    {
        Call.Result = ScriptValue();
        Call.Result.Type = ScriptValue::Kind::Null;
        if (SUCCEEDED(XmlDocument(Call.Name, &Target)))
        {
            Call.Result.Type = ScriptValue::Kind::Number;
            Call.Result.Number = RegisterHost(Target);
        }
        goto Done;
    }
    if (Call.Operation == ExternalOperation::Object)
    {
        Target = External();
        Call.Result = ScriptValue();
        Call.Result.Type = Target ? ScriptValue::Kind::Host : ScriptValue::Kind::Null;
        if (Target)
            Call.Result.Number = RegisterHost(Target);
        goto Done;
    }
    if (Call.Target == 0)
    {
        Target = External();
        if (!Target)
        {
            Trace("external." + Call.Name + ": host gives no external object");
            goto Done;
        }
    }
    else
    {
        Object = FindHost(Call.Target);
        if (!Object)
        {
            Call.Result.Text = "host object is gone";
            goto Done;
        }
        if (Call.Operation == ExternalOperation::Next)
        {
            NextItem(Object, Call);
            goto Done;
        }
        if (FAILED(Object->QueryInterface(IID_IDispatch, (void **)&Target)) || !Target)
        {
            Call.Result.Text = "host object is not scriptable";
            goto Done;
        }
    }
    if (Call.Operation == ExternalOperation::Enumerate)
    {
        Enumerate(Target, Call);
        goto Done;
    }
    if (Call.Name.empty())
    {
        Id = DISPID_VALUE;
        hr = S_OK;
    }
    else
    {
        std::wstring Name = Utf8ToWide(Call.Name);
        LPOLESTR Names[1] = { &Name[0] };
        IDispatchEx *Ex = nullptr;

        if (SUCCEEDED(Target->QueryInterface(IID_IDispatchEx, (void **)&Ex)) && Ex)
        {
            BSTR Text = SysAllocString(Name.c_str());

            hr = Text ? Ex->GetDispID(Text, fdexNameCaseSensitive, &Id) : E_OUTOFMEMORY;
            SysFreeString(Text);
            Ex->Release();
        }
        else
            hr = Target->GetIDsOfNames(IID_NULL, Names, 1, LOCALE_USER_DEFAULT, &Id);
    }
    if (Call.Operation == ExternalOperation::Describe)
    {
        Call.Result.Type = ScriptValue::Kind::Number;
        Call.Result.Number = FAILED(hr) ? 0 : DescribeMember(Target, Id);
        Trace("external describe " + Call.Name + " -> " + NumberLiteral(Call.Result.Number));
        goto Done;
    }
    if (FAILED(hr))
    {
        Trace("external." + Call.Name + ": unknown name");
        Call.Result.Text = "Object doesn't support property or method '" + Call.Name + "'";
        goto Done;
    }
    if (Call.Operation == ExternalOperation::CallThis || Call.Operation == ExternalOperation::CallEx)
        InvokeThis(Target, Id, Call);
    else
        InvokeMember(Target, Id, Call);

Done:
    if (Target)
        Target->Release();
    if (Object)
        Object->Release();
    Release();
}

static void
ScanMember(ITypeInfo *Info, DISPID Id, bool &Found, bool &Getter, bool &Callable, int Depth)
{
    TYPEATTR *Attributes = nullptr;

    if (Depth > 4 || FAILED(Info->GetTypeAttr(&Attributes)) || !Attributes)
        return;
    if (Attributes->typekind == TKIND_COCLASS)
    {
        for (UINT Index = 0; Index < Attributes->cImplTypes; Index++)
        {
            INT Flags = 0;
            HREFTYPE Reference;
            ITypeInfo *Implemented = nullptr;

            if (FAILED(Info->GetImplTypeFlags(Index, &Flags)) || (Flags & IMPLTYPEFLAG_FSOURCE))
                continue;
            if (SUCCEEDED(Info->GetRefTypeOfImplType(Index, &Reference)) &&
                SUCCEEDED(Info->GetRefTypeInfo(Reference, &Implemented)) && Implemented)
            {
                ScanMember(Implemented, Id, Found, Getter, Callable, Depth + 1);
                Implemented->Release();
            }
        }
        Info->ReleaseTypeAttr(Attributes);
        return;
    }
    for (UINT Index = 0; Index < Attributes->cFuncs; Index++)
    {
        FUNCDESC *Function = nullptr;
        UINT Parameters = 0;

        if (FAILED(Info->GetFuncDesc(Index, &Function)) || !Function)
            continue;
        if (Function->memid == Id)
        {
            Found = true;
            for (SHORT Parameter = 0; Parameter < Function->cParams; Parameter++)
            {
                if (!(Function->lprgelemdescParam[Parameter].paramdesc.wParamFlags & PARAMFLAG_FRETVAL))
                    Parameters++;
            }
            if (Function->invkind == INVOKE_FUNC || (Function->invkind == INVOKE_PROPERTYGET && Parameters))
                Callable = true;
            else if (Function->invkind == INVOKE_PROPERTYGET)
                Getter = true;
        }
        Info->ReleaseFuncDesc(Function);
    }
    for (UINT Index = 0; Index < Attributes->cVars; Index++)
    {
        VARDESC *Variable = nullptr;

        if (FAILED(Info->GetVarDesc(Index, &Variable)) || !Variable)
            continue;
        if (Variable->memid == Id)
            Found = Getter = true;
        Info->ReleaseVarDesc(Variable);
    }
    Info->ReleaseTypeAttr(Attributes);
}

int
Document::DescribeMember(IDispatch *Target, DISPID Id)
{
    IDispatchEx *Extended = nullptr;
    ITypeInfo *Info = nullptr;
    UINT Count = 0;
    DWORD Properties = 0;
    bool Getter = false, Callable = false, Found = false;

    if (SUCCEEDED(Target->QueryInterface(IID_IDispatchEx, (void **)&Extended)) && Extended)
    {
        Extended->Release();
        return 3;
    }
    if (SUCCEEDED(Target->GetTypeInfoCount(&Count)) && Count &&
        SUCCEEDED(Target->GetTypeInfo(0, LOCALE_USER_DEFAULT, &Info)) && Info)
    {
        ScanMember(Info, Id, Found, Getter, Callable, 0);
        Info->Release();
    }
    if (Found)
        return Getter ? 2 : Callable ? 1 : 3;
    if (SUCCEEDED(Target->QueryInterface(IID_IDispatchEx, (void **)&Extended)) && Extended)
    {
        HRESULT hr = Extended->GetMemberProperties(Id, grfdexPropCanAll, &Properties);
        Extended->Release();
        if (SUCCEEDED(hr))
        {
            if (Properties & fdexPropCanGet)
                return 2;
            if (Properties & fdexPropCanCall)
                return 1;
        }
    }
    return 3;
}

void
Document::InvokeMember(IDispatch *Target, DISPID Id, ExternalCall &Call)
{
    std::vector<VARIANT> Arguments(Call.Arguments.size());
    DISPID Named = DISPID_PROPERTYPUT;
    DISPPARAMS Params = { nullptr, nullptr, (UINT)Arguments.size(), 0 };
    EXCEPINFO Exception = {};
    VARIANT Result;
    WORD Flags;
    HRESULT hr;

    for (size_t Index = 0; Index < Arguments.size(); Index++)
    {
        VariantInit(&Arguments[Arguments.size() - 1 - Index]);
        ToVariant(Call.Arguments[Index], &Arguments[Arguments.size() - 1 - Index]);
    }
    Params.rgvarg = Arguments.empty() ? nullptr : Arguments.data();
    switch (Call.Operation)
    {
        case ExternalOperation::Get:
            Flags = DISPATCH_PROPERTYGET;
            break;
        case ExternalOperation::Put:
            Flags = DISPATCH_PROPERTYPUT;
            Params.rgdispidNamedArgs = &Named;
            Params.cNamedArgs = 1;
            break;
        default:
            Flags = DISPATCH_METHOD;
            break;
    }
    VariantInit(&Result);
    IDispatchEx *TargetEx = nullptr;
    IServiceProvider *Caller = nullptr;
    if (Id == DISPID_VALUE || FAILED(Target->QueryInterface(IID_IDispatchEx, (void **)&TargetEx)))
        TargetEx = nullptr;
    if (TargetEx)
    {
        IHTMLWindow2 *CallerWindow = nullptr;

        if (SUCCEEDED(get_parentWindow(&CallerWindow)) && CallerWindow)
        {
            assert(m_Window && static_cast<IHTMLWindow2 *>(m_Window) == CallerWindow);
            Caller = new (std::nothrow) ScriptCaller(m_Window);
            CallerWindow->Release();
        }
    }
    auto Call0 = [&](WORD How, VARIANT *Out) {
        return TargetEx ? TargetEx->InvokeEx(Id, LOCALE_USER_DEFAULT, How, &Params, Out, &Exception, Caller)
                        : Target->Invoke(Id, IID_NULL, 0, How, &Params, Out, &Exception, nullptr);
    };
    hr = Call0(Flags, Flags == DISPATCH_PROPERTYPUT || (Call.Discarded && Flags == DISPATCH_METHOD) ? nullptr : &Result);
    if (hr == DISP_E_MEMBERNOTFOUND && Flags == DISPATCH_METHOD && !TargetEx)
    {
        Flags = DISPATCH_METHOD | DISPATCH_PROPERTYGET;
        hr = Call0(Flags, &Result);
    }
    else if (FAILED(hr) && Flags == DISPATCH_PROPERTYPUT && Arguments.size() == 1 &&
             (V_VT(&Arguments[0]) == VT_DISPATCH || V_VT(&Arguments[0]) == VT_UNKNOWN))
    {
        hr = Call0(DISPATCH_PROPERTYPUTREF, nullptr);
    }
    if (TargetEx)
        TargetEx->Release();
    if (Caller)
        Caller->Release();
    for (VARIANT &Argument : Arguments)
        VariantClear(&Argument);
    if (SUCCEEDED(hr))
    {
        Call.Result = FromVariant(Result);
    }
    else
    {
        char Text[64];
        snprintf(Text, sizeof(Text), "external call failed: 0x%08lx", (unsigned long)hr);
        Trace("external." + Call.Name + " (flags " + std::to_string(Flags) + "): " + Text);
        Call.Result.Type = ScriptValue::Kind::Error;
        Call.Result.Text = Exception.bstrDescription ? WideToUtf8(Exception.bstrDescription) : Text;
    }
    SysFreeString(Exception.bstrSource);
    SysFreeString(Exception.bstrDescription);
    SysFreeString(Exception.bstrHelpFile);
    VariantClear(&Result);
}

void
Document::InvokeForeignGlobal(ExternalCall &Call)
{
    std::wstring Wide = Utf8ToWide(Call.Name);
    BSTR Name = SysAllocStringLen(Wide.data(), (UINT)Wide.size());
    std::vector<VARIANT> Arguments(Call.Arguments.size());
    DISPID Named = DISPID_PROPERTYPUT, Id = DISPID_UNKNOWN;
    DISPPARAMS Params = { nullptr, nullptr, (UINT)Arguments.size(), 0 };
    EXCEPINFO Exception = {};
    ULONG Engine = 0;
    VARIANT Result;
    WORD Flags;
    HRESULT hr;

    assert(Call.Operation == ExternalOperation::ForeignGlobal);
    Call.Result = ScriptValue();
    if (!Name)
        return;
    hr = ForeignGlobal(Name, fdexNameCaseInsensitive, &Engine, &Id);
    SysFreeString(Name);
    if (Call.Target == 0 || FAILED(hr))
    {
        Call.Result.Type = ScriptValue::Kind::Boolean;
        Call.Result.Boolean = SUCCEEDED(hr);
        return;
    }
    if (Call.Target == 2 && Arguments.size() != 1)
        return;
    for (size_t Index = 0; Index < Arguments.size(); Index++)
    {
        VariantInit(&Arguments[Arguments.size() - 1 - Index]);
        ToVariant(Call.Arguments[Index], &Arguments[Arguments.size() - 1 - Index]);
    }
    Params.rgvarg = Arguments.empty() ? nullptr : Arguments.data();
    Flags = Call.Target == 1 ? DISPATCH_PROPERTYGET : Call.Target == 2 ? DISPATCH_PROPERTYPUT : DISPATCH_METHOD;
    if (Flags == DISPATCH_PROPERTYPUT)
    {
        Params.rgdispidNamedArgs = &Named;
        Params.cNamedArgs = 1;
    }
    VariantInit(&Result);
    hr = ForeignInvoke(Engine, Id, ScriptLocale(), Flags, &Params, Flags == DISPATCH_PROPERTYPUT ? nullptr : &Result, &Exception, nullptr);
    for (VARIANT &Argument : Arguments)
        VariantClear(&Argument);
    if (SUCCEEDED(hr))
    {
        Call.Result = FromVariant(Result);
    }
    else
    {
        char Text[64];
        snprintf(Text, sizeof(Text), "foreign global call failed: 0x%08lx", (unsigned long)hr);
        Call.Result.Type = ScriptValue::Kind::Error;
        Call.Result.Text = Exception.bstrDescription ? WideToUtf8(Exception.bstrDescription) : Text;
    }
    SysFreeString(Exception.bstrSource);
    SysFreeString(Exception.bstrDescription);
    SysFreeString(Exception.bstrHelpFile);
    VariantClear(&Result);
}

void
Document::InvokeThis(IDispatch *Target, DISPID Id, ExternalCall &Call)
{
    const bool WithThis = Call.Operation == ExternalOperation::CallThis;
    std::vector<VARIANT> Arguments(Call.Arguments.size());
    DISPID Named = DISPID_THIS;
    DISPPARAMS Params = { nullptr, WithThis ? &Named : nullptr, (UINT)Arguments.size(), WithThis ? 1u : 0u };
    IDispatchEx *Extended = nullptr;
    EXCEPINFO Exception = {};
    VARIANT Result;
    HRESULT hr;

    if (WithThis && Arguments.empty())
    {
        Call.Result.Type = ScriptValue::Kind::Error;
        Call.Result.Text = "handler call without this";
        return;
    }
    for (VARIANT &Argument : Arguments)
        VariantInit(&Argument);
    if (WithThis)
    {
        ToVariant(Call.Arguments[0], &Arguments[0]);
        for (size_t Index = 1; Index < Arguments.size(); Index++)
            ToVariant(Call.Arguments[Index], &Arguments[Arguments.size() - Index]);
    }
    else
    {
        for (size_t Index = 0; Index < Arguments.size(); Index++)
            ToVariant(Call.Arguments[Index], &Arguments[Arguments.size() - 1 - Index]);
    }
    Params.rgvarg = Arguments.data();
    VariantInit(&Result);
    if (SUCCEEDED(Target->QueryInterface(IID_IDispatchEx, (void **)&Extended)) && Extended)
    {
        hr = Extended->InvokeEx(Id, 0, DISPATCH_METHOD, &Params, &Result, &Exception, nullptr);
        Extended->Release();
    }
    else
    {
        hr = Target->Invoke(Id, IID_NULL, 0, DISPATCH_METHOD, &Params, &Result, &Exception, nullptr);
    }
    for (VARIANT &Argument : Arguments)
        VariantClear(&Argument);
    if (SUCCEEDED(hr))
    {
        Call.Result = FromVariant(Result);
    }
    else
    {
        char Text[64];
        snprintf(Text, sizeof(Text), "handler call failed: 0x%08lx", (unsigned long)hr);
        Call.Result.Type = ScriptValue::Kind::Error;
        Call.Result.Text = Exception.bstrDescription ? WideToUtf8(Exception.bstrDescription) : Text;
    }
    SysFreeString(Exception.bstrSource);
    SysFreeString(Exception.bstrDescription);
    SysFreeString(Exception.bstrHelpFile);
    VariantClear(&Result);
}

void
Document::Enumerate(IDispatch *Target, ExternalCall &Call)
{
    DISPPARAMS NoArgs = {};
    IEnumVARIANT *Items = nullptr;
    VARIANT Result;
    HRESULT hr;

    VariantInit(&Result);
    hr = Target->Invoke(DISPID_NEWENUM, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD | DISPATCH_PROPERTYGET, &NoArgs,
                        &Result, nullptr, nullptr);
    if (SUCCEEDED(hr) && (V_VT(&Result) == VT_UNKNOWN || V_VT(&Result) == VT_DISPATCH) && V_UNKNOWN(&Result))
        hr = V_UNKNOWN(&Result)->QueryInterface(IID_IEnumVARIANT, (void **)&Items);
    else if (SUCCEEDED(hr))
        hr = E_NOINTERFACE;
    VariantClear(&Result);
    if (FAILED(hr) || !Items)
    {
        Trace("Enumerator: object is not a collection: " + std::to_string((unsigned long)hr));
        Call.Result.Type = ScriptValue::Kind::Error;
        Call.Result.Text = "Object is not a collection";
        return;
    }
    Call.Result.Type = ScriptValue::Kind::Number;
    Call.Result.Number = RegisterHost(Items);
    Items->Release();
}

void
Document::NextItem(IUnknown *Object, ExternalCall &Call)
{
    IEnumVARIANT *Items = nullptr;
    VARIANT Item;
    ULONG Fetched = 0;

    if (FAILED(Object->QueryInterface(IID_IEnumVARIANT, (void **)&Items)) || !Items)
    {
        Call.Result.Type = ScriptValue::Kind::Error;
        Call.Result.Text = "host object is not an enumerator";
        return;
    }
    VariantInit(&Item);
    if (Items->Next(1, &Item, &Fetched) == S_OK && Fetched == 1)
    {
        Call.Result = FromVariant(Item);
        Call.End = false;
    }
    else
    {
        Call.Result = ScriptValue();
        Call.End = true;
    }
    VariantClear(&Item);
    Items->Release();
}

double
Document::RegisterHost(IUnknown *Object)
{
    double Handle;

    AcquireSRWLockExclusive(&m_HostLock);
    for (const auto &Entry : m_Hosts)
    {
        if (Entry.second == Object)
        {
            Handle = Entry.first;
            ReleaseSRWLockExclusive(&m_HostLock);
            return Handle;
        }
    }
    Object->AddRef();
    Handle = m_NextHost++;
    m_Hosts[Handle] = Object;
    ReleaseSRWLockExclusive(&m_HostLock);
    return Handle;
}

IUnknown *
Document::FindHost(double Handle)
{
    IUnknown *Object = nullptr;

    AcquireSRWLockShared(&m_HostLock);
    auto Found = m_Hosts.find(Handle);
    if (Found != m_Hosts.end())
    {
        Object = Found->second;
        Object->AddRef();
    }
    ReleaseSRWLockShared(&m_HostLock);
    return Object;
}

void
Document::ReleaseHost(double Handle)
{
    IUnknown *Object = nullptr;

    AcquireSRWLockExclusive(&m_HostLock);
    auto Found = m_Hosts.find(Handle);
    if (Found != m_Hosts.end())
    {
        Object = Found->second;
        m_Hosts.erase(Found);
    }
    ReleaseSRWLockExclusive(&m_HostLock);
    if (Object)
        Object->Release();
}

PluginHost *
Document::FindPlugin(double Handle)
{
    auto Found = m_Plugins.find(Handle);

    if (Found == m_Plugins.end())
        return nullptr;
    Found->second->AddRef();
    return Found->second;
}

void
Document::ReleasePlugins()
{
    std::map<double, PluginHost *> Plugins;

    CloseForeignScripts();

    Plugins.swap(m_Plugins);
    for (const auto &Entry : Plugins)
    {
        Entry.second->Detach();
        Entry.second->Release();
    }
    assert(m_Plugins.empty());
}

void
Document::PluginFrame(IOleInPlaceFrame **Frame, IOleInPlaceUIWindow **Window, OLEINPLACEFRAMEINFO *Info)
{
    assert(Frame && Window);
    *Frame = m_Frame;
    if (m_Frame)
        m_Frame->AddRef();
    *Window = m_UIWindow;
    if (m_UIWindow)
        m_UIWindow->AddRef();
    if (Info)
    {
        UINT Size = Info->cb;

        *Info = m_FrameInfo;
        Info->cb = Size;
    }
}

HRESULT
Document::PluginService(REFGUID Service, REFIID Iid, void **Object)
{
    assert(Object);
    if (IsEqualGUID(Service, IID_IHTMLWindow2))
    {
        IUnknown *Inner = nullptr, *Wrapper = nullptr;
        HRESULT hr;

        if (!m_Window)
            return E_NOINTERFACE;
        hr = m_Window->QueryInterface(IID_IHTMLWindow2, (void **)&Inner);
        if (FAILED(hr))
            return hr;
        hr = WrapService(Inner, IID_IHTMLWindow2, &Wrapper);
        Inner->Release();
        if (FAILED(hr))
            return hr;
        hr = Wrapper->QueryInterface(Iid, Object);
        Wrapper->Release();
        return hr;
    }
    return m_ServiceProvider.QueryService(Service, Iid, Object);
}

HRESULT
Document::ScriptWindow(IDispatch **Window)
{
    IHTMLWindow2 *Found = nullptr;
    HRESULT hr;

    assert(Window);
    *Window = nullptr;
    hr = get_parentWindow(&Found);
    if (FAILED(hr))
        return hr;
    hr = Found->QueryInterface(IID_IDispatch, (void **)Window);
    Found->Release();
    return hr;
}

HRESULT
Document::ScriptServices(REFGUID Service, REFIID Iid, void **Object)
{
    IHTMLDocument2 *Node = nullptr;
    IServiceProvider *Services = nullptr;
    HRESULT hr;

    assert(Object);
    *Object = nullptr;
    hr = GetNode(&Node);
    if (FAILED(hr))
        return hr;
    hr = Node->QueryInterface(IID_IServiceProvider, (void **)&Services);
    Node->Release();
    if (FAILED(hr))
        return hr;
    hr = Services->QueryService(Service, Iid, Object);
    Services->Release();
    return hr;
}

HRESULT
Document::RunForeignScript(const std::wstring &Language, const std::wstring &Code, VARIANT *Result)
{
    if (!m_ScriptHost)
        m_ScriptHost.reset(new (std::nothrow) ScriptHost(this));
    if (!m_ScriptHost)
        return E_OUTOFMEMORY;
    return m_ScriptHost->ExecScript(Language, Code, Result);
}

void
Document::CloseForeignScripts()
{
    std::unique_ptr<ScriptHost> Host;

    Host.swap(m_ScriptHost);
    if (Host)
        Host->Close();
}

HRESULT
Document::PluginContainer(IOleContainer **Container)
{
    IHTMLDocument2 *Node = nullptr;
    HRESULT hr;

    assert(Container);
    hr = GetNode(&Node);
    if (FAILED(hr))
        return hr;
    hr = Node->QueryInterface(IID_IOleContainer, (void **)Container);
    Node->Release();
    return hr;
}

void
Document::PluginCall(ExternalCall &Call)
{
    const std::vector<ScriptValue> &Arguments = Call.Arguments;
    PluginHost *Plugin = nullptr;
    IDispatch *Dispatch = nullptr;

    Call.Result = ScriptValue();
    Call.Result.Type = ScriptValue::Kind::Null;
    if (Call.Operation == ExternalOperation::Plugin)
    {
        std::vector<PluginParam> Params;
        std::wstring Text = Utf8ToWide(Call.Name);
        CLSID Clsid;
        SIZE Pixels;
        size_t Start = 0;

        if (Arguments.size() < 5 || Arguments[0].Type != ScriptValue::Kind::Object ||
            Arguments[1].Type != ScriptValue::Kind::String || FAILED(CLSIDFromString(Text.c_str(), &Clsid)) ||
            m_Plugins.count(Arguments[0].Number))
        {
            return;
        }
        while (Start < Arguments[1].Text.size())
        {
            size_t End = Arguments[1].Text.find('\x1f', Start);
            std::string Item = Arguments[1].Text.substr(Start, End == std::string::npos ? std::string::npos : End - Start);
            size_t Split = Item.find('\x1e');

            if (Split != std::string::npos)
                Params.push_back({ Utf8ToWide(Item.substr(0, Split)), Utf8ToWide(Item.substr(Split + 1)) });
            if (End == std::string::npos)
                break;
            Start = End + 1;
        }
        Pixels.cx = (LONG)Arguments[3].Number;
        Pixels.cy = (LONG)Arguments[4].Number;
        if (FAILED(PluginHost::Create(static_cast<PluginOwner *>(this), Clsid, Params, ((int)Arguments[2].Number & 1) != 0,
                                      ((int)Arguments[2].Number & 2) != 0, &Pixels, &Plugin)))
        {
            return;
        }
        m_Plugins[Arguments[0].Number] = Plugin;
        Call.Result.Type = ScriptValue::Kind::Boolean;
        Call.Result.Boolean = true;
        if (SUCCEEDED(Plugin->ScriptDispatch(&Dispatch)))
        {
            Call.Result.Type = ScriptValue::Kind::Host;
            Call.Result.Number = RegisterHost(Dispatch);
            Dispatch->Release();
        }
        return;
    }
    Plugin = FindPlugin(Call.Target);
    if (!Plugin)
        return;
    switch (Call.Operation)
    {
        case ExternalOperation::PluginEvents:
        {
            std::vector<PluginEvent> Events;
            std::vector<VARIANT> Handlers(Arguments.size() / 2);

            for (size_t Index = 0; Index + 1 < Arguments.size(); Index += 2)
            {
                VARIANT &Handler = Handlers[Index / 2];

                VariantInit(&Handler);
                ToVariant(Arguments[Index + 1], &Handler);
                if (Arguments[Index].Type == ScriptValue::Kind::String && V_VT(&Handler) == VT_DISPATCH &&
                    V_DISPATCH(&Handler))
                {
                    Events.push_back({ Utf8ToWide(Arguments[Index].Text), V_DISPATCH(&Handler) });
                }
            }
            Plugin->BindEvents(Events);
            for (VARIANT &Handler : Handlers)
                VariantClear(&Handler);
            break;
        }
        case ExternalOperation::PluginActivate:
            if (Arguments.size() >= 4)
            {
                RECT Rect = { (LONG)Arguments[0].Number, (LONG)Arguments[1].Number, (LONG)Arguments[2].Number,
                              (LONG)Arguments[3].Number };

                Plugin->Activate(Rect);
            }
            break;
        case ExternalOperation::PluginAmbient:
            Plugin->AmbientChanged();
            break;
        case ExternalOperation::PluginObject:
            if (SUCCEEDED(Plugin->ControlDispatch(&Dispatch)))
            {
                Call.Result.Type = ScriptValue::Kind::Host;
                Call.Result.Number = RegisterHost(Dispatch);
                Dispatch->Release();
            }
            break;
        default:
            assert(false);
            break;
    }
    Plugin->Release();
}

void
Document::ReleaseHosts()
{
    std::map<double, IUnknown *> Hosts;

    AcquireSRWLockExclusive(&m_HostLock);
    Hosts.swap(m_Hosts);
    ReleaseSRWLockExclusive(&m_HostLock);
    for (const auto &Entry : Hosts)
        Entry.second->Release();
}

HRESULT
Document::CallScript(double Reference, DISPPARAMS *Params, VARIANT *Result)
{
    std::string Code = "__lntCall(" + NumberLiteral(Reference) + ", [";
    ScriptValue Value;

    if (Params)
    {
        for (UINT Index = Params->cArgs; Index > Params->cNamedArgs; Index--)
        {
            if (Index != Params->cArgs)
                Code += ", ";
            Code += Literal(Params->rgvarg[Index - 1]);
        }
    }
    Code += "])";
    if (!Evaluate(Code, Value))
        return E_FAIL;
    if (Value.Type == ScriptValue::Kind::Error)
        return DISP_E_EXCEPTION;
    return Result ? ToVariant(Value, Result) : S_OK;
}

ScriptCallback::ScriptCallback(Document *Owner, double Reference) : m_Owner(Owner), m_Reference(Reference)
{
    static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

ScriptCallback::~ScriptCallback()
{
    static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

STDMETHODIMP
ScriptCallback::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_LntWebCallback))
    {
        *Object = static_cast<IDispatch *>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG)
ScriptCallback::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
ScriptCallback::GetTypeInfoCount(UINT *Count)
{
    if (!Count)
        return E_POINTER;
    *Count = 0;
    return S_OK;
}

STDMETHODIMP
ScriptCallback::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    if (!Names || !Ids)
        return E_POINTER;
    for (UINT Index = 0; Index < Count; Index++)
        Ids[Index] = DISPID_UNKNOWN;
    return DISP_E_UNKNOWNNAME;
}

STDMETHODIMP
ScriptCallback::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *, UINT *)
{
    if (Id != DISPID_VALUE)
        return DISP_E_MEMBERNOTFOUND;
    if (!(Flags & (DISPATCH_METHOD | DISPATCH_PROPERTYGET)))
        return DISP_E_MEMBERNOTFOUND;
    if (Result)
        VariantInit(Result);
    return m_Owner->CallScript(m_Reference, Params, Result);
}

bool
Document::RunHook(const char *Code, ScriptValue &Result)
{
    if (!m_Started || !ViewScript(m_View))
        return false;
    bool Ran = EvaluateScript(ViewScript(m_View), Code, Result);
    return Ran;
}

bool
Document::Evaluate(const std::string &Code, ScriptValue &Result, bool Report)
{
    bool Done;

    AddRef();
    if (!m_Started || (m_Pending && !ViewScript(m_View)))
    {
        DocumentInfo Blank;

        Blank.InPlaceActive = m_InPlaceActive;
        Blank.ParentMode = FrameParentMode(m_FrameParent);
        LoadView(m_View, std::string(), m_Started ? std::string("about:blank") : m_Url, true, Blank);
        m_Started = true;
    }
    Done = EvaluateScript(ViewScript(m_View), Code, Result, Report);
    if (!Done)
        Trace("eval not run: " + Code.substr(0, 200));
    else if (Result.Type == ScriptValue::Kind::Error)
        Trace("eval error: " + Code.substr(0, 200) + " -> " + Result.Text);
    Release();
    return Done;
}

HRESULT
Document::WrapObject(double Handle, VARIANT *Result, bool Shared)
{
    std::vector<std::string> Interfaces;
    ScriptObject *Created;
    ScriptValue Kind;
    std::string Text;

    VariantInit(Result);
    AcquireSRWLockExclusive(&m_HostLock);
    auto It = m_Objects.find(Handle);
    if (Shared && It != m_Objects.end() && It->second->TryAddRef())
    {
        V_VT(Result) = VT_DISPATCH;
        V_DISPATCH(Result) = static_cast<IDispatch *>(It->second);
        ReleaseSRWLockExclusive(&m_HostLock);
        return S_OK;
    }
    ReleaseSRWLockExclusive(&m_HostLock);
    if (Evaluate("__lntInterfaces(__lntDeref(" + NumberLiteral(Handle) + "))", Kind) &&
        Kind.Type == ScriptValue::Kind::String)
    {
        Text = Kind.Text;
    }
    if (Text == "#document")
    {
        IHTMLDocument2 *Node = nullptr;
        HRESULT Status = GetNode(&Node);

        if (FAILED(Status))
            return Status;
        V_VT(Result) = VT_DISPATCH;
        V_DISPATCH(Result) = Node;
        return S_OK;
    }
    if (Text == "#window")
    {
        IHTMLWindow2 *Found = nullptr;
        HRESULT Status = get_parentWindow(&Found);

        if (FAILED(Status))
            return Status;
        V_VT(Result) = VT_DISPATCH;
        V_DISPATCH(Result) = Found;
        return S_OK;
    }
    if (Text == "#enum")
    {
        V_UNKNOWN(Result) = new (std::nothrow) ScriptEnum(this, Handle, 0);
        if (!V_UNKNOWN(Result))
            return E_OUTOFMEMORY;
        V_VT(Result) = VT_UNKNOWN;
        return S_OK;
    }
    for (size_t Start = 0; Start < Text.size();)
    {
        size_t End = Text.find(',', Start);

        if (End == std::string::npos)
            End = Text.size();
        if (End > Start)
            Interfaces.push_back(Text.substr(Start, End - Start));
        Start = End + 1;
    }
    Created = new (std::nothrow) ScriptObject(this, Handle, std::move(Interfaces));
    if (!Created)
        return E_OUTOFMEMORY;
    if (!Shared)
    {
        V_VT(Result) = VT_DISPATCH;
        V_DISPATCH(Result) = static_cast<IDispatch *>(Created);
        return S_OK;
    }
    AcquireSRWLockExclusive(&m_HostLock);
    It = m_Objects.find(Handle);
    if (It != m_Objects.end() && It->second->TryAddRef())
    {
        V_DISPATCH(Result) = static_cast<IDispatch *>(It->second);
    }
    else
    {
        m_Objects[Handle] = Created;
        V_DISPATCH(Result) = static_cast<IDispatch *>(Created);
        Created = nullptr;
    }
    V_VT(Result) = VT_DISPATCH;
    ReleaseSRWLockExclusive(&m_HostLock);
    if (Created)
        Created->Release();
    return S_OK;
}

void
Document::ObjectGone(double Handle, ScriptObject *Object)
{
    AcquireSRWLockExclusive(&m_HostLock);
    auto It = m_Objects.find(Handle);
    if (It != m_Objects.end() && It->second == Object)
        m_Objects.erase(It);
    ReleaseSRWLockExclusive(&m_HostLock);
}

HRESULT
Document::BridgeCall(const std::string &Target, const char *Interface, const char *Name, BridgeKind Kind,
                     VARIANT *Args, UINT Count, VARIANT *Result)
{
    ScriptValue Value;
    std::string Code = "__lntBridge(" + Target + ", " + Quote(Interface) + ", " + Quote(Name) + ", " +
                       std::to_string((int)Kind) + ", [";

    VariantInit(Result);
    for (UINT Item = 0; Item < Count; Item++)
        Code += (Item ? ", " : "") + Literal(Args[Item]);
    Code += "])";
    if (!Evaluate(Code, Value))
    {
        Trace(std::string("E_FAIL ") + Interface + "::" + Name + ": no script");
        return E_FAIL;
    }
    if (Value.Type == ScriptValue::Kind::Error)
    {
        if (Value.Text.find("lntweb-missing") != std::string::npos)
            return BridgeUnsupported(Interface, Name);
        size_t Status = Value.Text.find("lntweb-hresult:");
        if (Status != std::string::npos)
            return (HRESULT)strtoul(Value.Text.c_str() + Status + 15, nullptr, 10);
        Trace(std::string(Interface) + "::" + Name + ": " + Value.Text);
        return E_FAIL;
    }
    return ToVariant(Value, Result);
}

HRESULT
Document::DynamicIds(const std::string &Target, LPOLESTR *Names, UINT Count, DISPID *Ids)
{
    HRESULT Status;

    if (!Names || !Ids)
        return E_POINTER;
    if (!Count)
        return S_OK;
    Status = DynamicId(Target, WideToUtf8(Names[0]), false, &Ids[0]);
    if (FAILED(Status))
        Ids[0] = DISPID_UNKNOWN;
    return Status;
}

HRESULT
Document::DynamicId(const std::string &Target, const std::string &Name, bool Ensure, DISPID *Id)
{
    ScriptValue Found;
    std::string Key = Name;
    size_t Index;

    *Id = DISPID_UNKNOWN;
    if (!Ensure)
    {
        if (!Evaluate("__lntDynamicName(" + Target + ", " + Quote(Name) + ")", Found) ||
            !((Found.Type == ScriptValue::Kind::Boolean && Found.Boolean) || Found.Type == ScriptValue::Kind::String))
        {
            Trace("unknown name " + Target + "." + Name);
            return DISP_E_UNKNOWNNAME;
        }
        if (Found.Type == ScriptValue::Kind::String)
            Key = Found.Text;
    }
    for (Index = 0; Index < m_Names.size() && m_Names[Index] != Key; Index++)
        ;
    if (Index == m_Names.size())
        m_Names.push_back(Key);
    *Id = LNTWEB_DISPID_BASE + (DISPID)Index;
    return S_OK;
}

bool
Document::DynamicName(DISPID Id, std::string &Name)
{
    size_t Index = (size_t)(Id - LNTWEB_DISPID_BASE);

    if (Id < LNTWEB_DISPID_BASE || Index >= m_Names.size())
        return false;
    Name = m_Names[Index];
    return true;
}

HRESULT
Document::DynamicNext(const std::string &Target, DISPID Id, DISPID *Next)
{
    std::string After = "null", Name;
    ScriptValue Found;

    *Next = DISPID_STARTENUM;
    if (Id != DISPID_STARTENUM)
    {
        if (!DynamicName(Id, Name))
            return DISP_E_MEMBERNOTFOUND;
        After = Quote(Name);
    }
    if (!Evaluate("(function (k, c) { var i = c === null ? 0 : k.indexOf(c) + 1;"
                  " return (c === null || i > 0) && i < k.length ? k[i] : null; })(__lntDynamicKeys(" +
                      Target + "), " + After + ")",
                  Found))
        return E_FAIL;
    if (Found.Type != ScriptValue::Kind::String)
        return S_FALSE;
    return DynamicId(Target, Found.Text, true, Next);
}

HRESULT
Document::DynamicDelete(const std::string &Target, const std::string &Name)
{
    ScriptValue Done;

    if (!Evaluate("delete Object(" + Target + ")[" + Quote(Name) + "]", Done))
        return E_FAIL;
    return Done.Type == ScriptValue::Kind::Boolean && !Done.Boolean ? S_FALSE : S_OK;
}

HRESULT
Document::DynamicInvoke(const std::string &Target, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result)
{
    size_t Index = (size_t)(Id - LNTWEB_DISPID_BASE);
    UINT Count = Params ? Params->cArgs : 0;
    ScriptValue Value;
    std::string Code;

    if (Id < LNTWEB_DISPID_BASE || Index >= m_Names.size())
        return DISP_E_MEMBERNOTFOUND;
    if (Count && !Params->rgvarg)
        return E_INVALIDARG;
    std::string Member = Target + "[" + Quote(m_Names[Index]) + "]";
    if ((Flags & DISPATCH_METHOD) && !(Flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) &&
        Evaluate(Member, Value) && Value.Type == ScriptValue::Kind::Host)
    {
        VARIANT Callee, This;
        IDispatchEx *Extended = nullptr;
        std::vector<VARIANT> Arguments(Count + 1);
        DISPID Named = DISPID_THIS;
        DISPPARAMS Forward = { nullptr, &Named, Count + 1, 1 };
        EXCEPINFO Exception = {};
        HRESULT hr;

        VariantInit(&Callee);
        hr = ToVariant(Value, &Callee);
        if (FAILED(hr) || V_VT(&Callee) != VT_DISPATCH || !V_DISPATCH(&Callee))
        {
            VariantClear(&Callee);
            return FAILED(hr) ? hr : DISP_E_TYPEMISMATCH;
        }
        VariantInit(&This);
        if (Evaluate(Target, Value))
            ToVariant(Value, &This);
        Arguments[0] = This;
        for (UINT Item = 0; Item < Count; Item++)
            Arguments[Item + 1] = Params->rgvarg[Item];
        Forward.rgvarg = Arguments.data();
        if (Result)
            VariantInit(Result);
        if (SUCCEEDED(V_DISPATCH(&Callee)->QueryInterface(IID_IDispatchEx, (void **)&Extended)) && Extended)
        {
            hr = Extended->InvokeEx(DISPID_VALUE, 0, DISPATCH_METHOD, &Forward, Result, &Exception, nullptr);
            Extended->Release();
        }
        else
        {
            hr = V_DISPATCH(&Callee)->Invoke(DISPID_VALUE, IID_NULL, 0, DISPATCH_METHOD, &Forward, Result, &Exception,
                                             nullptr);
        }
        SysFreeString(Exception.bstrSource);
        SysFreeString(Exception.bstrDescription);
        SysFreeString(Exception.bstrHelpFile);
        VariantClear(&This);
        VariantClear(&Callee);
        return hr;
    }
    if (Flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF))
    {
        if (!Count)
            return DISP_E_PARAMNOTOPTIONAL;
        const VARIANT &Assigned = Params->rgvarg[0];

        Code = Member + " = " +
               (V_VT(&Assigned) == VT_BSTR && !V_BSTR(&Assigned) ? std::string("Object.assign(new String(\"\"), { __lntVt: 8, v: null })")
                                                                 : Literal(Assigned));
    }
    else if ((Flags & DISPATCH_METHOD) && (Count || !(Flags & DISPATCH_PROPERTYGET)))
    {
        Code = Member + "(";
        for (UINT Item = 0; Item < Count; Item++)
            Code += (Item ? ", " : "") + Literal(Params->rgvarg[Count - 1 - Item]);
        Code += ")";
    }
    else
    {
        Code = Member;
    }
    if (Result)
        VariantInit(Result);
    if (!Evaluate(Code, Value))
        return E_FAIL;
    if (Value.Type == ScriptValue::Kind::Error)
        return DISP_E_EXCEPTION;
    if (Result && Target == "document" && Flags == DISPATCH_PROPERTYGET && Value.Type == ScriptValue::Kind::Object)
    {
        ScriptValue Plugin;

        if (Evaluate("__lntDeref(" + NumberLiteral(Value.Number) + ").localName === \"object\"", Plugin) &&
            Plugin.Type == ScriptValue::Kind::Boolean && Plugin.Boolean)
            return WrapObject(Value.Number, Result, false);
    }
    return Result ? ToVariant(Value, Result) : S_OK;
}

std::string
Document::Literal(const VARIANT &Value)
{
    const VARIANT *Source = &Value;
    VARIANT Number;
    IUnknown *Object;
    std::string Text;

    if (V_VT(Source) == (VT_BYREF | VT_VARIANT))
        Source = V_VARIANTREF(Source);
    switch (V_VT(Source))
    {
        case VT_EMPTY:
            return "undefined";
        case VT_NULL:
            return "null";
        case VT_BOOL:
            return V_BOOL(Source) ? "true" : "false";
        case VT_BSTR:
            return Quote(V_BSTR(Source) ? WideToUtf8(V_BSTR(Source)) : std::string());
        case VT_ERROR:
            return "undefined";
        case VT_ARRAY | VT_VARIANT:
        {
            LONG Lower, Upper;

            if (!V_ARRAY(Source) || SafeArrayGetDim(V_ARRAY(Source)) != 1 ||
                FAILED(SafeArrayGetLBound(V_ARRAY(Source), 1, &Lower)) ||
                FAILED(SafeArrayGetUBound(V_ARRAY(Source), 1, &Upper)))
            {
                return "[]";
            }
            Text = "[";
            for (LONG Index = Lower; Index <= Upper; Index++)
            {
                VARIANT Item;

                VariantInit(&Item);
                if (SUCCEEDED(SafeArrayGetElement(V_ARRAY(Source), &Index, &Item)))
                {
                    Text += (Index > Lower ? ", " : "") + Literal(Item);
                    VariantClear(&Item);
                }
            }
            return Text + "]";
        }
        case VT_DISPATCH:
        case VT_UNKNOWN:
            if (!V_UNKNOWN(Source))
                return "null";
            if (SameObject(V_UNKNOWN(Source), static_cast<IHTMLDocument2 *>(this)) || IsNode(V_UNKNOWN(Source)))
                return "document";
            if (m_Window && SameObject(V_UNKNOWN(Source), static_cast<IHTMLWindow2 *>(m_Window)))
                return "globalThis";
            if (SUCCEEDED(V_UNKNOWN(Source)->QueryInterface(IID_LntWebObject, (void **)&Object)))
            {
                Text = "__lntDeref(" + NumberLiteral(static_cast<ScriptObject *>((IDispatch *)Object)->Handle()) + ")";
                Object->Release();
                return Text;
            }
            if (SUCCEEDED(V_UNKNOWN(Source)->QueryInterface(IID_LntWebCallback, (void **)&Object)))
            {
                Text = "__lntDeref(" + NumberLiteral(static_cast<ScriptCallback *>((IDispatch *)Object)->Reference()) + ")";
                Object->Release();
                return Text;
            }
            return "__lntHost(" + NumberLiteral(RegisterHost(V_UNKNOWN(Source))) + ")";
        default:
            VariantInit(&Number);
            if (SUCCEEDED(VariantChangeType(&Number, (VARIANT *)Source, 0, VT_R8)))
                return NumberLiteral(V_R8(&Number));
            return "undefined";
    }
}

ScriptValue
Document::FromVariant(const VARIANT &Value)
{
    const VARIANT *Source = &Value;
    ScriptValue Result;
    VARIANT Converted;

    if (V_VT(Source) == (VT_BYREF | VT_VARIANT))
        Source = V_VARIANTREF(Source);
    switch (V_VT(Source))
    {
        case VT_EMPTY:
            break;
        case VT_NULL:
            Result.Type = ScriptValue::Kind::Null;
            break;
        case VT_BOOL:
            Result.Type = ScriptValue::Kind::Boolean;
            Result.Boolean = V_BOOL(Source) != VARIANT_FALSE;
            break;
        case VT_BSTR:
            Result.Type = ScriptValue::Kind::String;
            Result.Text = V_BSTR(Source) ? WideToUtf8(V_BSTR(Source)) : std::string();
            break;
        case VT_DISPATCH:
        case VT_UNKNOWN:
        {
            IUnknown *Object = nullptr;

            if (!V_UNKNOWN(Source))
            {
                Result.Type = ScriptValue::Kind::Null;
                break;
            }
            if (SUCCEEDED(V_UNKNOWN(Source)->QueryInterface(IID_LntWebObject, (void **)&Object)))
            {
                Result.Type = ScriptValue::Kind::Object;
                Result.Number = static_cast<ScriptObject *>((IDispatch *)Object)->Handle();
                Object->Release();
                break;
            }
            if (SUCCEEDED(V_UNKNOWN(Source)->QueryInterface(IID_LntWebCallback, (void **)&Object)))
            {
                Result.Type = ScriptValue::Kind::Function;
                Result.Number = static_cast<ScriptCallback *>((IDispatch *)Object)->Reference();
                Object->Release();
                break;
            }
            Result.Type = ScriptValue::Kind::Host;
            Result.Number = RegisterHost(V_UNKNOWN(Source));
            break;
        }
        default:
            VariantInit(&Converted);
            if (SUCCEEDED(VariantChangeType(&Converted, (VARIANT *)Source, 0, VT_R8)))
            {
                Result.Type = ScriptValue::Kind::Number;
                Result.Number = V_R8(&Converted);
            }
            else if (SUCCEEDED(VariantChangeType(&Converted, (VARIANT *)Source, 0, VT_BSTR)))
            {
                Result.Type = ScriptValue::Kind::String;
                Result.Text = V_BSTR(&Converted) ? WideToUtf8(V_BSTR(&Converted)) : std::string();
                VariantClear(&Converted);
            }
            break;
    }
    return Result;
}

HRESULT
Document::ToVariant(const ScriptValue &Value, VARIANT *Result)
{
    VariantInit(Result);
    if (Value.Vt != VT_EMPTY)
    {
        ScriptValue Plain = Value;
        HRESULT hr;

        Plain.Vt = VT_EMPTY;
        if (Value.Vt == VT_BSTR && (Value.Type == ScriptValue::Kind::Null || Value.Type == ScriptValue::Kind::Undefined))
        {
            V_VT(Result) = VT_BSTR;
            V_BSTR(Result) = nullptr;
            return S_OK;
        }
        hr = ToVariant(Plain, Result);
        if (FAILED(hr) || V_VT(Result) == Value.Vt)
            return hr;
        hr = VariantChangeType(Result, Result, 0, Value.Vt);
        assert(SUCCEEDED(hr) || V_VT(Result) != Value.Vt);
        return hr;
    }
    switch (Value.Type)
    {
        case ScriptValue::Kind::Null:
            V_VT(Result) = VT_NULL;
            break;
        case ScriptValue::Kind::Boolean:
            V_VT(Result) = VT_BOOL;
            V_BOOL(Result) = Value.Boolean ? VARIANT_TRUE : VARIANT_FALSE;
            break;
        case ScriptValue::Kind::Number:
            if (Value.Number >= -2147483648.0 && Value.Number <= 2147483647.0 &&
                Value.Number == (double)(LONG)Value.Number)
            {
                V_VT(Result) = VT_I4;
                V_I4(Result) = (LONG)Value.Number;
            }
            else
            {
                V_VT(Result) = VT_R8;
                V_R8(Result) = Value.Number;
            }
            break;
        case ScriptValue::Kind::String:
            V_VT(Result) = VT_BSTR;
            V_BSTR(Result) = ToBstr(Value.Text);
            if (!V_BSTR(Result))
            {
                V_VT(Result) = VT_EMPTY;
                return E_OUTOFMEMORY;
            }
            break;
        case ScriptValue::Kind::Object:
            return WrapObject(Value.Number, Result);
        case ScriptValue::Kind::Function:
        {
            ScriptCallback *Callback = new (std::nothrow) ScriptCallback(this, Value.Number);
            if (!Callback)
                return E_OUTOFMEMORY;
            V_VT(Result) = VT_DISPATCH;
            V_DISPATCH(Result) = static_cast<IDispatch *>(Callback);
            break;
        }
        case ScriptValue::Kind::Host:
        {
            IUnknown *Object = Value.Number == 0 ? External() : FindHost(Value.Number);
            if (!Object)
                break;
            if (SUCCEEDED(Object->QueryInterface(IID_IDispatch, (void **)&V_DISPATCH(Result))))
            {
                V_VT(Result) = VT_DISPATCH;
            }
            else
            {
                V_VT(Result) = VT_UNKNOWN;
                V_UNKNOWN(Result) = Object;
                Object->AddRef();
            }
            Object->Release();
            break;
        }
        default:
            break;
    }
    return S_OK;
}

HRESULT
Document::ToElement(const ScriptValue &Value, IHTMLElement **Result)
{
    *Result = nullptr;
    if (Value.Type == ScriptValue::Kind::Error)
        return E_FAIL;
    if (Value.Type != ScriptValue::Kind::Object)
        return S_OK;
    VARIANT Wrapped;
    HRESULT Status = WrapObject(Value.Number, &Wrapped);
    if (FAILED(Status))
        return Status;
    if (V_VT(&Wrapped) == VT_DISPATCH && V_DISPATCH(&Wrapped) &&
        FAILED(V_DISPATCH(&Wrapped)->QueryInterface(IID_IHTMLElement, (void **)Result)))
    {
        *Result = nullptr;
    }
    VariantClear(&Wrapped);
    return S_OK;
}

template <class Interface>
STDMETHODIMP
TearOff<Interface>::QueryInterface(REFIID Iid, void **Object)
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(Iid, Object);
}

template <class Interface>
STDMETHODIMP_(ULONG)
TearOff<Interface>::AddRef()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

template <class Interface>
STDMETHODIMP_(ULONG)
TearOff<Interface>::Release()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

static HRESULT
GetAmbient(IOleClientSite *Site, DISPID Id, VARIANT *Value)
{
    IDispatch *Dispatch = nullptr;
    DISPPARAMS NoArgs = {};
    UINT ArgError = 0;
    HRESULT hr;

    VariantInit(Value);
    hr = Site->QueryInterface(IID_IDispatch, (void **)&Dispatch);
    if (FAILED(hr) || !Dispatch)
        return FAILED(hr) ? hr : E_NOINTERFACE;
    hr = Dispatch->Invoke(Id, IID_NULL, LOCALE_SYSTEM_DEFAULT, DISPATCH_PROPERTYGET, &NoArgs, Value, nullptr, &ArgError);
    Dispatch->Release();
    return hr;
}

STDMETHODIMP
OleControl::OnAmbientPropertyChange(DISPID Id)
{
    VARIANT Value;
    HRESULT hr;

    if (!m_Owner->m_Site)
        return S_OK;
    switch (Id)
    {
        case DISPID_AMBIENT_USERMODE:
        case DISPID_AMBIENT_DLCONTROL:
        case DISPID_AMBIENT_OFFLINEIFNOTCONNECTED:
        case DISPID_AMBIENT_SILENT:
        case DISPID_AMBIENT_USERAGENT:
        case DISPID_AMBIENT_PALETTE:
            if (Id == DISPID_AMBIENT_OFFLINEIFNOTCONNECTED || Id == DISPID_AMBIENT_SILENT)
            {
                hr = GetAmbient(m_Owner->m_Site, DISPID_AMBIENT_DLCONTROL, &Value);
                if (SUCCEEDED(hr) && V_VT(&Value) == VT_I4)
                    m_Owner->m_DownloadControl = V_I4(&Value);
                VariantClear(&Value);
            }
            hr = GetAmbient(m_Owner->m_Site, Id, &Value);
            Trace("ambient property " + std::to_string(Id) + (SUCCEEDED(hr) ? " read, type " + std::to_string(V_VT(&Value))
                                                                             : std::string(" not provided by the site")));
            if (SUCCEEDED(hr) && Id == DISPID_AMBIENT_DLCONTROL && V_VT(&Value) == VT_I4)
                m_Owner->m_DownloadControl = V_I4(&Value);
            if (SUCCEEDED(hr) && Id == DISPID_AMBIENT_USERMODE && V_VT(&Value) == VT_BOOL)
                m_Owner->m_UserMode = V_BOOL(&Value) ? Document::UserMode::Browse : Document::UserMode::Edit;
            VariantClear(&Value);
            return S_OK;
    }
    Trace("unsupported ambient property " + std::to_string(Id));
    return E_FAIL;
}

static const DWORD CommandFlags[] = {
    0,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    0,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    0, 0, 0, 0, 0, 0,
    OLECMDF_SUPPORTED,
    0,
    OLECMDF_SUPPORTED | OLECMDF_ENABLED,
    OLECMDF_SUPPORTED,
    0, 0,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    0, 0, 0, 0, 0,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
    0, 0,
    OLECMDF_SUPPORTED,
    0, 0, 0,
    OLECMDF_SUPPORTED,
    OLECMDF_SUPPORTED,
};

C_ASSERT(ARRAYSIZE(CommandFlags) == OLECMDID_GETPRINTTEMPLATE + 1);

struct EditCommandInfo
{
    ULONG Id;
    PCWSTR Name;
    bool Latches;
};

static const EditCommandInfo EditCommands[] = {
    { IDM_SELECTALL, L"selectall", false },
    { IDM_DELETE, L"delete", false },
    { IDM_FONTNAME, L"fontname", false },
    { IDM_FONTSIZE, L"fontsize", false },
    { IDM_BOLD, L"bold", true },
    { IDM_FORECOLOR, L"forecolor", false },
    { IDM_ITALIC, L"italic", true },
    { IDM_JUSTIFYCENTER, L"justifycenter", true },
    { IDM_JUSTIFYLEFT, L"justifyleft", true },
    { IDM_JUSTIFYRIGHT, L"justifyright", true },
    { IDM_UNDERLINE, L"underline", true },
    { IDM_HORIZONTALLINE, L"inserthorizontalrule", false },
    { IDM_ORDERLIST, L"insertorderedlist", true },
    { IDM_UNORDERLIST, L"insertunorderedlist", true },
    { IDM_INDENT, L"indent", false },
    { IDM_OUTDENT, L"outdent", false },
};

static const EditCommandInfo *
FindEditCommand(ULONG Id)
{
    for (const auto &Command : EditCommands)
    {
        if (Command.Id == Id)
            return &Command;
    }
    return nullptr;
}

DWORD
CommandTarget::MshtmlFlags(ULONG Id)
{
    const EditCommandInfo *Command = FindEditCommand(Id);
    VARIANT_BOOL State = VARIANT_FALSE;
    BSTR Name;

    if (!Command)
        return 0;
    if (Id == IDM_SELECTALL)
        return OLECMDF_SUPPORTED | OLECMDF_ENABLED;
    if (m_Owner->m_UserMode != Document::UserMode::Edit || m_Owner->m_State < READYSTATE_INTERACTIVE)
        return OLECMDF_SUPPORTED;
    if (!Command->Latches)
        return OLECMDF_SUPPORTED | OLECMDF_ENABLED;
    Name = SysAllocString(Command->Name);
    if (Name && FAILED(static_cast<IHTMLDocument2 *>(m_Owner)->queryCommandState(Name, &State)))
        State = VARIANT_FALSE;
    SysFreeString(Name);
    return OLECMDF_SUPPORTED | OLECMDF_ENABLED | (State ? OLECMDF_LATCHED : 0);
}

HRESULT
CommandTarget::EditCommand(ULONG Id, VARIANT *In, VARIANT *Out)
{
    const EditCommandInfo *Command = FindEditCommand(Id);
    IHTMLDocument2 *Html = static_cast<IHTMLDocument2 *>(m_Owner);
    VARIANT_BOOL Done = VARIANT_FALSE;
    VARIANT Value;
    BSTR Name;
    HRESULT hr = S_OK;

    assert(Command);
    Name = SysAllocString(Command->Name);
    if (!Name)
        return E_OUTOFMEMORY;
    VariantInit(&Value);
    if (In && V_VT(In) != VT_EMPTY)
        hr = VariantChangeType(&Value, In, 0, VT_BSTR);
    if (SUCCEEDED(hr) && (V_VT(&Value) != VT_EMPTY || (Id != IDM_FONTNAME && Id != IDM_FONTSIZE && Id != IDM_FORECOLOR)))
    {
        hr = Html->execCommand(Name, VARIANT_FALSE, Value, &Done);
        if (SUCCEEDED(hr))
            m_Owner->UpdateDoc(LNTWEB_UPDATE_UI);
    }
    VariantClear(&Value);
    if (SUCCEEDED(hr) && Out && (Id == IDM_FONTNAME || Id == IDM_FONTSIZE))
    {
        hr = Html->queryCommandValue(Name, &Value);
        if (SUCCEEDED(hr))
        {
            VariantClear(Out);
            hr = VariantChangeType(Out, &Value, 0, Id == IDM_FONTNAME ? VT_BSTR : VT_I4);
            VariantClear(&Value);
        }
    }
    /* TODO: IDM_FORECOLOR does not report the current color through the output argument */
    SysFreeString(Name);
    return hr;
}

STDMETHODIMP
CommandTarget::QueryStatus(const GUID *Group, ULONG Count, OLECMD *Commands, OLECMDTEXT *)
{
    IOleCommandTarget *Host = nullptr;
    OLECMD Command;

    if (!Count)
        return S_OK;
    if (!Commands)
        return E_POINTER;
    if (!Group)
    {
        for (ULONG i = 0; i < Count; i++)
        {
            if (Commands[i].cmdID < OLECMDID_OPEN || Commands[i].cmdID >= ARRAYSIZE(CommandFlags))
            {
                Commands[i].cmdf = 0;
                continue;
            }
            Commands[i].cmdf = CommandFlags[Commands[i].cmdID];
            if ((Commands[i].cmdID == OLECMDID_OPEN || Commands[i].cmdID == OLECMDID_NEW) && m_Owner->m_Site &&
                SUCCEEDED(m_Owner->m_Site->QueryInterface(IID_IOleCommandTarget, (void **)&Host)) && Host)
            {
                Command.cmdID = Commands[i].cmdID;
                Command.cmdf = 0;
                if (SUCCEEDED(Host->QueryStatus(nullptr, 1, &Command, nullptr)) && Command.cmdf)
                    Commands[i].cmdf = Command.cmdf;
                Host->Release();
                Host = nullptr;
            }
        }
        return (Commands[Count - 1].cmdf & OLECMDF_SUPPORTED) ? S_OK : OLECMDERR_E_NOTSUPPORTED;
    }
    if (IsEqualGUID(*Group, CGID_MSHTML))
    {
        for (ULONG i = 0; i < Count; i++)
        {
            Commands[i].cmdf = MshtmlFlags(Commands[i].cmdID);
            if (!Commands[i].cmdf)
                Trace("CGID_MSHTML command " + std::to_string(Commands[i].cmdID) + " not supported");
        }
        return (Commands[Count - 1].cmdf & OLECMDF_SUPPORTED) ? S_OK : OLECMDERR_E_NOTSUPPORTED;
    }
    Trace("QueryStatus for unknown command group " + GuidText(*Group));
    return OLECMDERR_E_UNKNOWNGROUP;
}

STDMETHODIMP
CommandTarget::Exec(const GUID *Group, DWORD Id, DWORD Option, VARIANT *In, VARIANT *Out)
{
    if (!Group)
    {
        if (Id < OLECMDID_OPEN || Id >= ARRAYSIZE(CommandFlags) || !CommandFlags[Id])
            return OLECMDERR_E_NOTSUPPORTED;
        switch (Id)
        {
            case OLECMDID_ONUNLOAD:
            {
                ScriptValue Message;
                bool Leave = true;

                if (m_Owner->RunHook("__lntBeforeUnload()", Message) && Message.Type == ScriptValue::Kind::String &&
                    Option != OLECMDEXECOPT_DONTPROMPTUSER)
                {
                    Leave = m_Owner->ConfirmLeave(Utf8ToWide(Message.Text));
                }
                if (Out)
                {
                    V_VT(Out) = VT_BOOL;
                    V_BOOL(Out) = Leave ? VARIANT_TRUE : VARIANT_FALSE;
                }
                return S_OK;
            }
            case OLECMDID_STOP:
            case OLECMDID_STOPDOWNLOAD:
            {
                ScriptValue Ignored;

                m_Owner->StopLoading();
                m_Owner->RunHook("__lntStop()", Ignored);
                return S_OK;
            }
            case OLECMDID_REFRESH:
                return m_Owner->Refresh(Option, In, Out, true);
        }
        Trace("E_NOTIMPL IOleCommandTarget::Exec command " + std::to_string(Id));
        return E_NOTIMPL;
    }
    if (IsEqualGUID(*Group, CGID_MSHTML) && Id == IDM_EDITMODE)
        return m_Owner->SetupEditMode();
    if (IsEqualGUID(*Group, CGID_MSHTML) && FindEditCommand(Id))
        return EditCommand(Id, In, Out);
    if (IsEqualGUID(*Group, CGID_MSHTML) || IsEqualGUID(*Group, CGID_Explorer) || IsEqualGUID(*Group, CGID_ShellDocView))
    {
        Trace("Exec of " + GuidText(*Group) + " command " + std::to_string(Id) + " not supported");
        return OLECMDERR_E_NOTSUPPORTED;
    }
    Trace("Exec for unknown command group " + GuidText(*Group));
    return OLECMDERR_E_UNKNOWNGROUP;
}

HRESULT
MarkupServices::Container(const char *Name, VARIANT *Args, UINT Count, IMarkupContainer **Result)
{
    VARIANT Value;
    HRESULT hr;

    assert(Result);
    *Result = nullptr;
    hr = m_Owner->BridgeCall("document", "IMarkupServices", Name, BridgeKind::Call, Args, Count, &Value);
    if (FAILED(hr))
        return hr;
    if (V_VT(&Value) == VT_DISPATCH && V_DISPATCH(&Value))
        hr = V_DISPATCH(&Value)->QueryInterface(IID_IMarkupContainer, (void **)Result);
    else
        hr = E_FAIL;
    VariantClear(&Value);
    return hr;
}

HRESULT
MarkupServices::Unsupported(const char *Name)
{
    Trace(std::string("E_NOTIMPL IMarkupServices::") + Name);
    return E_NOTIMPL;
}

STDMETHODIMP
MarkupServices::CreateMarkupContainer(IMarkupContainer **Result)
{
    if (!Result)
        return E_POINTER;
    return Container("CreateMarkupContainer", nullptr, 0, Result);
}

STDMETHODIMP
MarkupServices::ParseString(OLECHAR *Html, DWORD Flags, IMarkupContainer **Result, IMarkupPointer *Start,
                            IMarkupPointer *Finish)
{
    VARIANT Args[1];

    if (!Result)
        return E_POINTER;
    *Result = nullptr;
    if (Start || Finish)
        return Unsupported("ParseString with markup pointers");
    if (Flags)
        Trace("IMarkupServices::ParseString ignores flags " + std::to_string(Flags));
    V_VT(&Args[0]) = VT_BSTR;
    V_BSTR(&Args[0]) = Html;
    return Container("ParseString", Args, 1, Result);
}

/* TODO: markup pointers, element and text editing, tag ids and undo units are not implemented */
STDMETHODIMP
MarkupServices::CreateMarkupPointer(IMarkupPointer **Pointer)
{
    IHTMLDocument2 *Owning = nullptr;
    HRESULT hr;

    if (!Pointer)
        return E_POINTER;
    *Pointer = nullptr;
    hr = m_Owner->QueryInterface(IID_IHTMLDocument2, (void **)&Owning);
    if (FAILED(hr))
        return hr;
    hr = MarkupPointer::Create(Owning, Pointer);
    Owning->Release();
    return hr;
}

STDMETHODIMP MarkupServices::CreateElement(ELEMENT_TAG_ID, OLECHAR *, IHTMLElement **) { return Unsupported("CreateElement"); }
STDMETHODIMP MarkupServices::CloneElement(IHTMLElement *, IHTMLElement **) { return Unsupported("CloneElement"); }
STDMETHODIMP MarkupServices::InsertElement(IHTMLElement *, IMarkupPointer *, IMarkupPointer *) { return Unsupported("InsertElement"); }
STDMETHODIMP MarkupServices::RemoveElement(IHTMLElement *) { return Unsupported("RemoveElement"); }
STDMETHODIMP MarkupServices::Remove(IMarkupPointer *, IMarkupPointer *) { return Unsupported("Remove"); }
STDMETHODIMP MarkupServices::Copy(IMarkupPointer *, IMarkupPointer *, IMarkupPointer *) { return Unsupported("Copy"); }
STDMETHODIMP MarkupServices::Move(IMarkupPointer *, IMarkupPointer *, IMarkupPointer *) { return Unsupported("Move"); }
STDMETHODIMP MarkupServices::InsertText(OLECHAR *, LONG, IMarkupPointer *) { return Unsupported("InsertText"); }
STDMETHODIMP MarkupServices::ParseGlobal(HGLOBAL, DWORD, IMarkupContainer **, IMarkupPointer *, IMarkupPointer *) { return Unsupported("ParseGlobal"); }
STDMETHODIMP MarkupServices::IsScopedElement(IHTMLElement *, BOOL *) { return Unsupported("IsScopedElement"); }
STDMETHODIMP MarkupServices::GetElementTagId(IHTMLElement *, ELEMENT_TAG_ID *) { return Unsupported("GetElementTagId"); }
STDMETHODIMP MarkupServices::GetTagIDForName(BSTR, ELEMENT_TAG_ID *) { return Unsupported("GetTagIDForName"); }
STDMETHODIMP MarkupServices::GetNameForTagID(ELEMENT_TAG_ID, BSTR *) { return Unsupported("GetNameForTagID"); }
STDMETHODIMP MarkupServices::MovePointersToRange(IHTMLTxtRange *, IMarkupPointer *, IMarkupPointer *) { return Unsupported("MovePointersToRange"); }
STDMETHODIMP MarkupServices::MoveRangeToPointers(IMarkupPointer *, IMarkupPointer *, IHTMLTxtRange *) { return Unsupported("MoveRangeToPointers"); }
STDMETHODIMP MarkupServices::BeginUndoUnit(OLECHAR *) { return Unsupported("BeginUndoUnit"); }
STDMETHODIMP MarkupServices::EndUndoUnit() { return Unsupported("EndUndoUnit"); }

STDMETHODIMP
WindowForBindingUI::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IWindowForBindingUI))
    {
        *Object = nullptr;
        return E_NOINTERFACE;
    }
    *Object = static_cast<IWindowForBindingUI *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP
WindowForBindingUI::GetWindow(REFGUID, HWND *Window)
{
    if (!Window)
        return E_INVALIDARG;
    *Window = m_Owner->m_WindowCreated ? m_Owner->m_View : m_Owner->m_Parking;
    return S_OK;
}

class EditServices : public IHTMLEditServices
{
public:
    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        *Object = nullptr;
        if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IHTMLEditServices))
            return E_NOINTERFACE;
        *Object = static_cast<IHTMLEditServices *>(this);
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
            delete this;
        return Refs;
    }
    /* TODO: edit designers and selection services */
    STDMETHODIMP AddDesigner(IHTMLEditDesigner *) override { return E_NOTIMPL; }
    STDMETHODIMP RemoveDesigner(IHTMLEditDesigner *) override { return E_NOTIMPL; }
    STDMETHODIMP GetSelectionServices(IMarkupContainer *, ISelectionServices **Services) override
    {
        if (Services)
            *Services = nullptr;
        return E_NOTIMPL;
    }
    STDMETHODIMP MoveToSelectionAnchor(IMarkupPointer *) override { return E_NOTIMPL; }
    STDMETHODIMP MoveToSelectionEnd(IMarkupPointer *) override { return E_NOTIMPL; }
    STDMETHODIMP SelectRange(IMarkupPointer *, IMarkupPointer *, SELECTION_TYPE) override { return E_NOTIMPL; }

private:
    virtual ~EditServices() = default;

    LONG m_Refs = 1;
};

STDMETHODIMP
ServiceProvider::QueryService(REFGUID Service, REFIID Iid, void **Object)
{
    IServiceProvider *Host = nullptr;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualGUID(Service, SID_SContainerDispatch))
        return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(Iid, Object);
    if (IsEqualGUID(Service, IID_IWindowForBindingUI))
        return m_Owner->m_BindingUI.QueryInterface(Iid, Object);
    if (IsEqualGUID(Service, SID_SInternetHostSecurityManager))
    {
        if (!m_Owner->m_HostSecurity)
            m_Owner->m_HostSecurity = new (std::nothrow) HostSecurityManager(static_cast<IHTMLDocument2 *>(m_Owner));
        if (!m_Owner->m_HostSecurity)
            return E_OUTOFMEMORY;
        return m_Owner->m_HostSecurity->QueryInterface(Iid, Object);
    }
    if (IsEqualGUID(Service, SID_SHTMLEditServices))
    {
        EditServices *Services = new (std::nothrow) EditServices;

        if (!Services)
            return E_OUTOFMEMORY;
        hr = Services->QueryInterface(Iid, Object);
        Services->Release();
        return hr;
    }
    if (m_Owner->m_Site && SUCCEEDED(m_Owner->m_Site->QueryInterface(IID_IServiceProvider, (void **)&Host)) && Host)
    {
        hr = Host->QueryService(Service, Iid, Object);
        Host->Release();
        if (SUCCEEDED(hr))
            return hr;
    }
    Trace("QueryService miss " + GuidText(Service) + " " + GuidText(Iid));
    return E_NOINTERFACE;
}

STDMETHODIMP
CustomDoc::SetUIHandler(IDocHostUIHandler *Handler)
{
    Trace(Handler ? "SetUIHandler" : "SetUIHandler(NULL)");
    if (m_Owner->m_CustomUI && m_Owner->m_UIHandler == Handler)
        return S_OK;
    m_Owner->m_CustomUI = true;
    if (Handler)
        Handler->AddRef();
    if (m_Owner->m_UIHandler)
        m_Owner->m_UIHandler->Release();
    m_Owner->m_UIHandler = Handler;
    return S_OK;
}

#define LNTWEB_SAFETY_OPTIONS (INTERFACESAFE_FOR_UNTRUSTED_CALLER | INTERFACESAFE_FOR_UNTRUSTED_DATA)

STDMETHODIMP
ObjectSafety::GetInterfaceSafetyOptions(REFIID Iid, DWORD *Supported, DWORD *Enabled)
{
    IUnknown *Interface = nullptr;

    if (!Supported || !Enabled)
        return E_POINTER;
    if (FAILED(QueryInterface(Iid, (void **)&Interface)) || !Interface)
        return E_NOINTERFACE;
    Interface->Release();
    *Supported = LNTWEB_SAFETY_OPTIONS;
    *Enabled = m_Enabled;
    return S_OK;
}

STDMETHODIMP
ObjectSafety::SetInterfaceSafetyOptions(REFIID Iid, DWORD Mask, DWORD Enabled)
{
    IUnknown *Interface = nullptr;

    Trace("SetInterfaceSafetyOptions " + GuidText(Iid) + " mask " + std::to_string(Mask) + " enabled " +
          std::to_string(Enabled));
    if (FAILED(QueryInterface(Iid, (void **)&Interface)) || !Interface)
        return E_NOINTERFACE;
    Interface->Release();
    if (Mask & ~LNTWEB_SAFETY_OPTIONS)
        return E_FAIL;
    m_Enabled = (m_Enabled & ~Mask) | (Enabled & Mask);
    return S_OK;
}

EnumUnknown::EnumUnknown(const std::vector<IUnknown *> &Items, size_t Position) : m_Items(Items), m_Position(Position)
{
    for (IUnknown *Item : m_Items)
        Item->AddRef();
}

EnumUnknown::~EnumUnknown()
{
    for (IUnknown *Item : m_Items)
        Item->Release();
}

STDMETHODIMP
EnumUnknown::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (!IsEqualIID(Iid, IID_IUnknown) && !IsEqualIID(Iid, IID_IEnumUnknown))
        return E_NOINTERFACE;
    *Object = static_cast<IEnumUnknown *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
EnumUnknown::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
EnumUnknown::Next(ULONG Count, IUnknown **Items, ULONG *Fetched)
{
    ULONG Done = 0;

    if (!Items && Count)
        return E_POINTER;
    if (Count > 1 && !Fetched)
        return E_INVALIDARG;
    while (Done < Count && m_Position < m_Items.size())
    {
        Items[Done] = m_Items[m_Position++];
        Items[Done]->AddRef();
        Done++;
    }
    if (Fetched)
        *Fetched = Done;
    return Done == Count ? S_OK : S_FALSE;
}

STDMETHODIMP
EnumUnknown::Skip(ULONG Count)
{
    size_t Left = m_Items.size() - m_Position;

    m_Position += Count < Left ? Count : Left;
    return Count <= Left ? S_OK : S_FALSE;
}

STDMETHODIMP
EnumUnknown::Reset()
{
    m_Position = 0;
    return S_OK;
}

STDMETHODIMP
EnumUnknown::Clone(IEnumUnknown **Clone)
{
    if (!Clone)
        return E_POINTER;
    *Clone = new (std::nothrow) EnumUnknown(m_Items, m_Position);
    return *Clone ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
OleContainer::EnumObjects(DWORD Flags, IEnumUnknown **Objects)
{
    if (!Objects)
        return E_POINTER;
    Trace("EnumObjects flags " + std::to_string(Flags));
    *Objects = new (std::nothrow) EnumUnknown(std::vector<IUnknown *>());
    return *Objects ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
OleContainer::LockContainer(BOOL Lock)
{
    if (Lock)
    {
        InterlockedIncrement(&m_Locks);
        AddRef();
        return S_OK;
    }
    if (InterlockedCompareExchange(&m_Locks, 0, 0) <= 0)
        return E_UNEXPECTED;
    InterlockedDecrement(&m_Locks);
    Release();
    return S_OK;
}

static HRESULT
DocumentTypeInfo(REFGUID Guid, ITypeInfo **Info)
{
    ITypeLib *Library = nullptr;
    HRESULT hr;

    *Info = nullptr;
    hr = LoadRegTypeLib(LIBID_MSHTML, 4, 0, LOCALE_SYSTEM_DEFAULT, &Library);
    if (FAILED(hr))
    {
        Trace("MSHTML type library not registered: " + std::to_string((unsigned long)hr));
        return hr;
    }
    hr = Library->GetTypeInfoOfGuid(Guid, Info);
    Library->Release();
    return hr;
}

STDMETHODIMP
ClassInfo::GetClassInfo(ITypeInfo **Info)
{
    if (!Info)
        return E_POINTER;
    return DocumentTypeInfo(CLSID_HTMLDocument, Info);
}

STDMETHODIMP
ClassInfo::GetGUID(DWORD Kind, GUID *Guid)
{
    if (!Guid)
        return E_POINTER;
    if (Kind != GUIDKIND_DEFAULT_SOURCE_DISP_IID)
    {
        *Guid = GUID_NULL;
        return E_INVALIDARG;
    }
    *Guid = DIID_HTMLDocumentEvents;
    return S_OK;
}

STDMETHODIMP
ClassInfo::GetMultiTypeInfoCount(ULONG *Count)
{
    if (!Count)
        return E_POINTER;
    *Count = 1;
    return S_OK;
}

STDMETHODIMP
ClassInfo::GetInfoOfIndex(ULONG Index, DWORD Flags, ITypeInfo **CoClass, DWORD *TypeFlags, ULONG *Reserved,
                          IID *Primary, IID *Source)
{
    HRESULT hr;

    if (Index)
        return E_INVALIDARG;
    if (Flags & MULTICLASSINFO_GETTYPEINFO)
    {
        if (!CoClass || !TypeFlags)
            return E_POINTER;
        *TypeFlags = 0;
        hr = DocumentTypeInfo(CLSID_HTMLDocument, CoClass);
        if (FAILED(hr))
            return hr;
    }
    if (Flags & MULTICLASSINFO_GETNUMRESERVEDDISPIDS)
    {
        if (!Reserved)
            return E_POINTER;
        *Reserved = 0;
    }
    if (Flags & MULTICLASSINFO_GETIIDPRIMARY)
    {
        if (!Primary)
            return E_POINTER;
        *Primary = DIID_DispHTMLDocument;
    }
    if (Flags & MULTICLASSINFO_GETIIDSOURCE)
    {
        if (!Source)
            return E_POINTER;
        *Source = DIID_HTMLDocumentEvents;
    }
    return S_OK;
}

STDMETHODIMP
PersistFile::GetClassID(CLSID *Clsid)
{
    if (!Clsid)
        return E_INVALIDARG;
    *Clsid = CLSID_HTMLDocument;
    return S_OK;
}

STDMETHODIMP
PersistFile::Load(LPCOLESTR Name, DWORD)
{
    IMoniker *Moniker = nullptr;
    HRESULT hr;

    if (!Name)
        return E_INVALIDARG;
    Trace("IPersistFile::Load " + WideToUtf8(Name));
    hr = CreateURLMonikerEx(nullptr, Name, &Moniker, URL_MK_UNIFORM);
    if (FAILED(hr))
        return hr;
    hr = static_cast<IPersistMoniker *>(m_Owner)->Load(TRUE, Moniker, nullptr, 0);
    Moniker->Release();
    if (SUCCEEDED(hr))
        m_File = Name;
    return hr;
}

STDMETHODIMP
PersistFile::Save(LPCOLESTR Name, BOOL Remember)
{
    BSTR Markup = nullptr;
    HANDLE File;
    DWORD Written;
    HRESULT hr;

    if (!Name)
        Name = m_File.c_str();
    if (!*Name)
        return E_INVALIDARG;
    hr = m_Owner->GetString("document.documentElement ? document.documentElement.outerHTML : ''", &Markup);
    if (FAILED(hr))
        return hr;
    std::string Text = WideToUtf8(Markup ? Markup : L"");
    SysFreeString(Markup);
    File = CreateFileW(Name, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (File == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32(GetLastError());
    if (!WriteFile(File, Text.data(), (DWORD)Text.size(), &Written, nullptr) || Written != Text.size())
        hr = HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(File);
    if (SUCCEEDED(hr) && Remember)
        m_File = Name;
    return hr;
}

STDMETHODIMP
PersistFile::GetCurFile(LPOLESTR *Name)
{
    static const WCHAR Default[] = L"*.htm";
    const WCHAR *Source = m_File.empty() ? Default : m_File.c_str();
    size_t Size = (wcslen(Source) + 1) * sizeof(WCHAR);

    if (!Name)
        return E_POINTER;
    *Name = (LPOLESTR)CoTaskMemAlloc(Size);
    if (!*Name)
        return E_OUTOFMEMORY;
    memcpy(*Name, Source, Size);
    return m_File.empty() ? S_FALSE : S_OK;
}

STDMETHODIMP
PersistHistory::GetClassID(CLSID *Clsid)
{
    if (!Clsid)
        return E_INVALIDARG;
    *Clsid = CLSID_HTMLDocument;
    return S_OK;
}

STDMETHODIMP
PersistHistory::SaveHistory(IStream *Stream)
{
    std::wstring Url = Utf8ToWide(m_Owner->m_Url);
    DWORD Length = (DWORD)Url.size();
    HRESULT hr;

    if (!Stream)
        return E_INVALIDARG;
    hr = Stream->Write(&Length, sizeof(Length), nullptr);
    if (SUCCEEDED(hr))
        hr = Stream->Write(Url.data(), Length * sizeof(WCHAR), nullptr);
    return hr;
}

STDMETHODIMP
PersistHistory::LoadHistory(IStream *Stream, IBindCtx *)
{
    IMoniker *Moniker = nullptr;
    DWORD Length = 0;
    ULONG Read = 0;
    HRESULT hr;

    if (!Stream)
        return E_INVALIDARG;
    hr = Stream->Read(&Length, sizeof(Length), &Read);
    if (FAILED(hr) || Read != sizeof(Length) || !Length || Length > 0x10000)
        return E_FAIL;
    std::wstring Url(Length, L'\0');
    hr = Stream->Read(&Url[0], Length * sizeof(WCHAR), &Read);
    if (FAILED(hr) || Read != Length * sizeof(WCHAR))
        return E_FAIL;
    Trace("LoadHistory " + WideToUtf8(Url));
    if (m_Owner->m_WebBrowser && m_Owner->m_DocObjectService)
    {
        BOOL Cancel = FALSE;

        m_Owner->m_DocObjectService->FireBeforeNavigate2(nullptr, Url.c_str(), 0x40, nullptr, nullptr, 0, nullptr,
                                                         TRUE, &Cancel);
        if (Cancel)
            return S_OK;
        return m_Owner->NavigateUrl(Url, false, std::string(), std::string(), false, true);
    }
    hr = CreateURLMonikerEx(nullptr, Url.c_str(), &Moniker, URL_MK_UNIFORM);
    if (FAILED(hr))
        return hr;
    hr = m_Owner->LoadMoniker(Moniker, nullptr);
    Moniker->Release();
    return hr;
}

STDMETHODIMP
PersistHistory::SetPositionCookie(DWORD Cookie)
{
    if ((LONG)Cookie < 0)
        return E_INVALIDARG;
    m_Owner->ApplyScroll((int)Cookie);
    return S_OK;
}

STDMETHODIMP
PersistHistory::GetPositionCookie(DWORD *Cookie)
{
    if (!Cookie)
        return E_POINTER;
    *Cookie = (DWORD)(m_Owner->m_PendingScroll >= 0 ? m_Owner->m_PendingScroll : GetViewScroll(m_Owner->View()));
    return S_OK;
}

STDMETHODIMP
MonikerProp::PutProperty(MONIKERPROPERTY Property, LPCWSTR Value)
{
    Trace("moniker property " + std::to_string(Property) + " = " + (Value ? WideToUtf8(Value) : std::string("(null)")));
    switch (Property)
    {
        case MIMETYPEPROP:
            m_Mime = Value ? Value : L"";
            return S_OK;
        case CLASSIDPROP:
            return S_OK;
        default:
            LNTWEB_TRACE_NOTIMPL();
            return E_NOTIMPL;
    }
}

STDMETHODIMP
HlinkTarget::Navigate(DWORD Flags, LPCWSTR Location)
{
    RECT Rect = {};

    Trace("IHlinkTarget::Navigate flags " + std::to_string(Flags) +
          (Location ? " location " + WideToUtf8(Location) : std::string()));
    if (!m_Owner->m_Site)
        return E_FAIL;
    return static_cast<IOleObject *>(m_Owner)->DoVerb(OLEIVERB_SHOW, nullptr, nullptr, -1, nullptr, &Rect);
}

STDMETHODIMP
HlinkTarget::GetMoniker(LPCWSTR, DWORD, IMoniker **Moniker)
{
    if (!Moniker)
        return E_POINTER;
    return static_cast<IPersistMoniker *>(m_Owner)->GetCurMoniker(Moniker);
}

STDMETHODIMP
HlinkTarget::GetFriendlyName(LPCWSTR, LPWSTR *Name)
{
    BSTR Title = nullptr;
    HRESULT hr;

    if (!Name)
        return E_POINTER;
    *Name = nullptr;
    hr = m_Owner->get_title(&Title);
    if (FAILED(hr))
        return hr;
    size_t Size = (SysStringLen(Title) + 1) * sizeof(WCHAR);
    *Name = (LPWSTR)CoTaskMemAlloc(Size);
    if (*Name)
        memcpy(*Name, Title ? Title : L"", Size);
    SysFreeString(Title);
    return *Name ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
DispatchEx::GetTypeInfoCount(UINT *Count)
{
    return m_Owner->GetTypeInfoCount(Count);
}

STDMETHODIMP
DispatchEx::GetTypeInfo(UINT Index, LCID Lcid, ITypeInfo **Info)
{
    return m_Owner->GetTypeInfo(Index, Lcid, Info);
}

STDMETHODIMP
DispatchEx::GetIDsOfNames(REFIID Iid, LPOLESTR *Names, UINT Count, LCID Lcid, DISPID *Ids)
{
    return m_Owner->GetIDsOfNames(Iid, Names, Count, Lcid, Ids);
}

STDMETHODIMP
DispatchEx::Invoke(DISPID Id, REFIID Iid, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
                   EXCEPINFO *Exception, UINT *ArgError)
{
    return m_Owner->Invoke(Id, Iid, Lcid, Flags, Params, Result, Exception, ArgError);
}

STDMETHODIMP
DispatchEx::GetDispID(BSTR Name, DWORD Flags, DISPID *Id)
{
    HRESULT hr;

    if (!Name || !Id)
        return E_POINTER;
    hr = m_Owner->NamesForFlags(&Name, 1, Flags, Id);
    if (hr == DISP_E_UNKNOWNNAME && (Flags & fdexNameEnsure))
    {
        ScriptValue Allowed;

        if (m_Owner->Evaluate("__lntExpando()", Allowed) && Allowed.Type == ScriptValue::Kind::Boolean && !Allowed.Boolean)
            return DISP_E_UNKNOWNNAME;
        hr = m_Owner->DynamicId("document", WideToUtf8(Name), true, Id);
    }
    return hr;
}

STDMETHODIMP
DispatchEx::DeleteMemberByName(BSTR Name, DWORD)
{
    DISPID Id;

    if (!Name)
        return E_POINTER;
    if (SUCCEEDED(m_Owner->GetIDsOfNames(IID_NULL, &Name, 1, LOCALE_SYSTEM_DEFAULT, &Id)) && Id < LNTWEB_DISPID_BASE)
        return S_FALSE;
    return m_Owner->DynamicDelete("document", WideToUtf8(Name));
}

STDMETHODIMP
DispatchEx::DeleteMemberByDispID(DISPID Id)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExDeleteByDispID(m_Owner, Info, "document", Id);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
DispatchEx::GetMemberProperties(DISPID Id, DWORD Fetch, DWORD *Properties)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExMemberProperties(m_Owner, Info, "document", Id, Fetch, Properties);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
DispatchEx::GetMemberName(DISPID Id, BSTR *Name)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExMemberName(m_Owner, Info, Id, Name);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
DispatchEx::GetNextDispID(DWORD, DISPID Id, DISPID *Next)
{
    ITypeInfo *Info = nullptr;
    HRESULT hr;

    m_Owner->GetTypeInfo(0, LOCALE_SYSTEM_DEFAULT, &Info);
    hr = ExNextDispID(m_Owner, Info, "document", m_Builtins, m_Listed, Id, Next);
    if (Info)
        Info->Release();
    return hr;
}

STDMETHODIMP
DispatchEx::InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                     IServiceProvider *)
{
    if (Flags == (DISPATCH_METHOD | DISPATCH_PROPERTYGET) && (!Params || !Params->cArgs) && !LegacyDispatchMode(m_Owner))
        Flags = DISPATCH_PROPERTYGET;
    return m_Owner->Invoke(Id, IID_NULL, Lcid, Flags, Params, Result, Exception, nullptr);
}

STDMETHODIMP
DispatchEx::GetNameSpaceParent(IUnknown **Parent)
{
    IHTMLWindow2 *Window = nullptr;
    HRESULT hr;

    if (!Parent)
        return E_POINTER;
    *Parent = nullptr;
    hr = m_Owner->get_parentWindow(&Window);
    if (FAILED(hr))
        return hr;
    hr = Window->QueryInterface(IID_IUnknown, (void **)Parent);
    Window->Release();
    return hr;
}


static const struct
{
    LONG Verb;
    const WCHAR *Name;
    DWORD Attributes;
} DocumentVerbs[] = {
    { OLEIVERB_PRIMARY, L"&Open", OLEVERBATTRIB_ONCONTAINERMENU },
    { OLEIVERB_SHOW, L"&Show", 0 },
    { OLEIVERB_UIACTIVATE, L"&Edit", 0 },
    { OLEIVERB_INPLACEACTIVATE, L"&Activate", 0 },
    { OLEIVERB_HIDE, L"&Hide", 0 },
};

STDMETHODIMP
VerbEnum::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IEnumOLEVERB))
    {
        *Object = static_cast<IEnumOLEVERB *>(this);
        AddRef();
        return S_OK;
    }
    *Object = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG)
VerbEnum::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
VerbEnum::Next(ULONG Count, OLEVERB *Verbs, ULONG *Fetched)
{
    ULONG Done = 0;

    if (!Verbs)
        return E_POINTER;
    if (Count > 1 && !Fetched)
        return E_INVALIDARG;
    while (Done < Count && m_Position < ARRAYSIZE(DocumentVerbs))
    {
        const auto &Verb = DocumentVerbs[m_Position];
        size_t Size = (wcslen(Verb.Name) + 1) * sizeof(WCHAR);
        LPOLESTR Name = (LPOLESTR)CoTaskMemAlloc(Size);

        if (!Name)
        {
            while (Done)
                CoTaskMemFree(Verbs[--Done].lpszVerbName);
            if (Fetched)
                *Fetched = 0;
            return E_OUTOFMEMORY;
        }
        memcpy(Name, Verb.Name, Size);
        Verbs[Done].lVerb = Verb.Verb;
        Verbs[Done].lpszVerbName = Name;
        Verbs[Done].fuFlags = MF_STRING | MF_ENABLED;
        Verbs[Done].grfAttribs = Verb.Attributes;
        Done++;
        m_Position++;
    }
    if (Fetched)
        *Fetched = Done;
    return Done == Count ? S_OK : S_FALSE;
}

STDMETHODIMP
VerbEnum::Skip(ULONG Count)
{
    ULONG Left = ARRAYSIZE(DocumentVerbs) - m_Position;

    assert(m_Position <= ARRAYSIZE(DocumentVerbs));
    if (Count > Left)
    {
        m_Position = ARRAYSIZE(DocumentVerbs);
        return S_FALSE;
    }
    m_Position += Count;
    return S_OK;
}

STDMETHODIMP
VerbEnum::Reset()
{
    m_Position = 0;
    return S_OK;
}

STDMETHODIMP
VerbEnum::Clone(IEnumOLEVERB **Copy)
{
    if (!Copy)
        return E_POINTER;
    *Copy = new (std::nothrow) VerbEnum(m_Position);
    return *Copy ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
SnapshotData::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDataObject))
    {
        *Object = static_cast<IDataObject *>(this);
        AddRef();
        return S_OK;
    }
    *Object = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG)
SnapshotData::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

const std::string *
SnapshotData::Find(const FORMATETC *Format) const
{
    for (const auto &Item : m_Items)
    {
        if (Item.first == Format->cfFormat)
            return &Item.second;
    }
    return nullptr;
}

STDMETHODIMP
SnapshotData::QueryGetData(FORMATETC *Format)
{
    if (!Format)
        return E_INVALIDARG;
    if (!Find(Format))
        return DV_E_FORMATETC;
    if (Format->dwAspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    if (Format->lindex != -1)
        return DV_E_LINDEX;
    if (!(Format->tymed & TYMED_HGLOBAL))
        return DV_E_TYMED;
    return S_OK;
}

STDMETHODIMP
SnapshotData::GetData(FORMATETC *Format, STGMEDIUM *Medium)
{
    HRESULT hr;
    HGLOBAL Global;

    if (!Medium)
        return E_INVALIDARG;
    hr = QueryGetData(Format);
    if (hr != S_OK)
        return hr;
    const std::string *Bytes = Find(Format);
    Global = GlobalAlloc(GMEM_MOVEABLE, Bytes->size() ? Bytes->size() : 1);
    if (!Global)
        return E_OUTOFMEMORY;
    memcpy(GlobalLock(Global), Bytes->data(), Bytes->size());
    GlobalUnlock(Global);
    Medium->tymed = TYMED_HGLOBAL;
    Medium->hGlobal = Global;
    Medium->pUnkForRelease = nullptr;
    return S_OK;
}

STDMETHODIMP
SnapshotData::GetDataHere(FORMATETC *Format, STGMEDIUM *Medium)
{
    HRESULT hr;

    if (!Medium)
        return E_INVALIDARG;
    hr = QueryGetData(Format);
    if (hr != S_OK)
        return hr;
    if (Medium->tymed != TYMED_HGLOBAL || !Medium->hGlobal)
        return DV_E_TYMED;
    const std::string *Bytes = Find(Format);
    if (GlobalSize(Medium->hGlobal) < Bytes->size())
        return STG_E_MEDIUMFULL;
    memcpy(GlobalLock(Medium->hGlobal), Bytes->data(), Bytes->size());
    GlobalUnlock(Medium->hGlobal);
    return S_OK;
}

STDMETHODIMP
SnapshotData::GetCanonicalFormatEtc(FORMATETC *In, FORMATETC *Out)
{
    if (!In || !Out)
        return E_INVALIDARG;
    *Out = *In;
    Out->ptd = nullptr;
    return DATA_S_SAMEFORMATETC;
}

STDMETHODIMP
SnapshotData::EnumFormatEtc(DWORD Direction, IEnumFORMATETC **Formats)
{
    std::vector<FORMATETC> List;

    if (!Formats)
        return E_POINTER;
    *Formats = nullptr;
    if (Direction != DATADIR_GET)
        return E_NOTIMPL;
    for (const auto &Item : m_Items)
        List.push_back({ Item.first, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL });
    return CreateFormatEnumerator((UINT)List.size(), List.data(), Formats);
}

DropTarget::DropTarget(Document *Owner) : m_Owner(Owner)
{
    static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

DropTarget::~DropTarget()
{
    static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

STDMETHODIMP
DropTarget::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDropTarget))
    {
        *Object = static_cast<IDropTarget *>(this);
        AddRef();
        return S_OK;
    }
    *Object = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG)
DropTarget::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

static CLIPFORMAT
UrlFormat()
{
    static CLIPFORMAT Format;

    if (!Format)
        Format = (CLIPFORMAT)RegisterClipboardFormatW(L"UniformResourceLocatorW");
    return Format;
}

static bool
DroppedUrl(IDataObject *Data, std::wstring &Url)
{
    std::string Bytes;

    if (ReadGlobal(Data, CF_HDROP, Bytes) && Bytes.size() > sizeof(DROPFILES))
    {
        const DROPFILES *Files = (const DROPFILES *)Bytes.data();
        WCHAR Link[L_MAX_URL_LENGTH];
        DWORD Size = ARRAYSIZE(Link);
        std::wstring Path;

        if (Files->pFiles >= Bytes.size())
            return false;
        if (Files->fWide)
            Path = Utf8ToWide(WideBytes(Bytes.substr(Files->pFiles)));
        else
            Path = Utf8ToWide(AnsiBytes(Bytes.substr(Files->pFiles)));
        if (Path.empty() || FAILED(UrlCreateFromPathW(Path.c_str(), Link, &Size, 0)))
            return false;
        Url = Link;
        return true;
    }
    if (ReadGlobal(Data, UrlFormat(), Bytes))
    {
        Url = Utf8ToWide(WideBytes(Bytes));
        return !Url.empty();
    }
    return false;
}

static bool
CanDrop(IDataObject *Data)
{
    FORMATETC Files = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    FORMATETC Link = { UrlFormat(), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };

    return Data && (Data->QueryGetData(&Files) == S_OK || Data->QueryGetData(&Link) == S_OK);
}

DWORD
DropTarget::Choose(bool Accept, DWORD Allowed)
{
    if (!Accept)
        return DROPEFFECT_NONE;
    if (Allowed & DROPEFFECT_COPY)
        return DROPEFFECT_COPY;
    if (Allowed & DROPEFFECT_LINK)
        return DROPEFFECT_LINK;
    return DROPEFFECT_NONE;
}

STDMETHODIMP
DropTarget::DragEnter(IDataObject *Data, DWORD, POINTL, DWORD *Effect)
{
    if (!Effect)
        return E_INVALIDARG;
    m_Accept = CanDrop(Data);
    *Effect = Choose(m_Accept, *Effect);
    return S_OK;
}

STDMETHODIMP
DropTarget::DragOver(DWORD, POINTL, DWORD *Effect)
{
    if (!Effect)
        return E_INVALIDARG;
    *Effect = Choose(m_Accept, *Effect);
    return S_OK;
}

STDMETHODIMP
DropTarget::DragLeave()
{
    m_Accept = false;
    return S_OK;
}

STDMETHODIMP
DropTarget::Drop(IDataObject *Data, DWORD, POINTL, DWORD *Effect)
{
    std::wstring Url;
    bool Accept = CanDrop(Data);

    if (!Effect)
        return E_INVALIDARG;
    m_Accept = false;
    *Effect = Choose(Accept, *Effect);
    if (*Effect == DROPEFFECT_NONE)
        return S_OK;
    if (!DroppedUrl(Data, Url))
    {
        *Effect = DROPEFFECT_NONE;
        return S_OK;
    }
    return m_Owner->NavigateTo(Url);
}

LoadCallback::LoadCallback(Document *Owner, const std::string &Url) : m_Owner(Owner), m_Url(Url)
{
    static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

LoadCallback::~LoadCallback()
{
    if (m_Binding)
        m_Binding->Release();
    if (m_Previous)
        m_Previous->Release();
    static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

void
LoadCallback::SetPost(std::string &&Body, std::string &&ContentType)
{
    m_Post = true;
    m_Body = std::move(Body);
    m_ContentType = std::move(ContentType);
}

void
LoadCallback::Chain(IBindStatusCallback *Previous)
{
    assert(!m_Previous);
    m_Previous = Previous;
    if (m_Previous)
        m_Previous->AddRef();
}

STDMETHODIMP
LoadCallback::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IBindStatusCallback))
        *Object = static_cast<IBindStatusCallback *>(this);
    else if (IsEqualIID(Iid, IID_IServiceProvider))
        *Object = static_cast<IServiceProvider *>(this);
    else if (IsEqualIID(Iid, IID_IHttpNegotiate))
        *Object = static_cast<IHttpNegotiate *>(this);
    else
    {
        *Object = nullptr;
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
LoadCallback::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    assert(Refs >= 0);
    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
LoadCallback::OnStartBinding(DWORD Reserved, IBinding *Binding)
{
    if (Binding)
        Binding->AddRef();
    if (m_Binding)
        m_Binding->Release();
    m_Binding = Binding;
    if (m_Previous)
        m_Previous->OnStartBinding(Reserved, Binding);
    return S_OK;
}

STDMETHODIMP
LoadCallback::GetPriority(LONG *Priority)
{
    if (!Priority)
        return E_INVALIDARG;
    *Priority = THREAD_PRIORITY_NORMAL;
    return S_OK;
}

STDMETHODIMP
LoadCallback::OnLowResource(DWORD Reserved)
{
    if (m_Previous)
        m_Previous->OnLowResource(Reserved);
    return S_OK;
}

STDMETHODIMP
LoadCallback::OnProgress(ULONG Progress, ULONG Maximum, ULONG Status, LPCWSTR Text)
{
    if (Status == BINDSTATUS_REDIRECTING && Text)
        m_Url = WideToUtf8(Text);
    if (Status == BINDSTATUS_MIMETYPEAVAILABLE && Text && !m_Done)
    {
        if (m_Owner->NavigateExternal(this, Text, m_Url))
        {
            Abort();
            return S_OK;
        }
        m_Owner->CommitNavigation(this);
        m_Owner->SetContentType(Text);
    }
    if (m_Previous)
        m_Previous->OnProgress(Progress, Maximum, Status, Text);
    return S_OK;
}

STDMETHODIMP
LoadCallback::GetBindInfo(DWORD *Flags, BINDINFO *Info)
{
    ULONG Size;

    if (!Flags || !Info)
        return E_INVALIDARG;
    Size = Info->cbSize;
    if (Size < FIELD_OFFSET(BINDINFO, dwOptions))
        return E_INVALIDARG;
    ZeroMemory(Info, Size);
    Info->cbSize = Size;
    Info->dwBindVerb = BINDVERB_GET;
    if (Size >= FIELD_OFFSET(BINDINFO, dwOptionsFlags))
        Info->dwOptions = BINDINFO_OPTIONS_USE_IE_ENCODING;
    *Flags = BINDF_ASYNCHRONOUS | BINDF_ASYNCSTORAGE | BINDF_PULLDATA;
    if (!m_Post)
        return S_OK;
    HGLOBAL Global = GlobalAlloc(GMEM_FIXED, m_Body.size() ? m_Body.size() : 1);
    if (!Global)
        return E_OUTOFMEMORY;
    memcpy(Global, m_Body.data(), m_Body.size());
    Info->dwBindVerb = BINDVERB_POST;
    Info->stgmedData.tymed = TYMED_HGLOBAL;
    Info->stgmedData.hGlobal = Global;
    Info->stgmedData.pUnkForRelease = nullptr;
    Info->cbstgmedData = (DWORD)m_Body.size();
    *Flags |= BINDF_FORMS_SUBMIT | BINDF_PRAGMA_NO_CACHE;
    return S_OK;
}

void
LoadCallback::Drain(IStream *Stream)
{
    char Buffer[16384];
    ULONG Read;
    HRESULT hr;

    assert(Stream);
    for (;;)
    {
        Read = 0;
        hr = Stream->Read(Buffer, sizeof(Buffer), &Read);
        if (Read)
            m_Data.append(Buffer, Read);
        if (FAILED(hr) || hr == S_FALSE || !Read)
            break;
    }
}

STDMETHODIMP
LoadCallback::OnDataAvailable(DWORD, DWORD, FORMATETC *, STGMEDIUM *Medium)
{
    if (m_Done)
        return S_OK;
    m_Owner->CommitNavigation(this);
    if (!m_Headers && m_Binding)
    {
        m_Headers = true;
        m_Owner->ReadHeaders(m_Binding);
    }
    if (Medium && Medium->tymed == TYMED_ISTREAM && Medium->pstm)
        Drain(Medium->pstm);
    return S_OK;
}

STDMETHODIMP
LoadCallback::OnStopBinding(HRESULT Result, LPCWSTR Error)
{
    if (m_Previous)
        m_Previous->OnStopBinding(Result, Error);
    if (m_Binding)
    {
        m_Binding->Release();
        m_Binding = nullptr;
    }
    if (m_Done)
        return S_OK;
    m_Done = true;
    AddRef();
    m_Owner->LoadFinished(this, Result, m_Data, m_Url);
    Release();
    return S_OK;
}

STDMETHODIMP
LoadCallback::OnObjectAvailable(REFIID, IUnknown *)
{
    return S_OK;
}

STDMETHODIMP
LoadCallback::QueryService(REFGUID Service, REFIID Iid, void **Object)
{
    IServiceProvider *Owner = nullptr;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualGUID(Service, IID_IWindowForBindingUI) && IsEqualIID(Iid, IID_IWindowForBindingUI))
        *Object = static_cast<IWindowForBindingUI *>(this);
    else if (IsEqualGUID(Service, IID_IBindCallbackRedirect) && IsEqualIID(Iid, IID_IBindCallbackRedirect))
        *Object = static_cast<IBindCallbackRedirect *>(this);
    if (*Object)
    {
        AddRef();
        return S_OK;
    }
    hr = static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(IID_IServiceProvider, (void **)&Owner);
    if (FAILED(hr))
        return hr;
    hr = Owner->QueryService(Service, Iid, Object);
    Owner->Release();
    return hr;
}

STDMETHODIMP
LoadCallback::GetWindow(REFGUID, HWND *Window)
{
    if (!Window)
        return E_INVALIDARG;
    *Window = m_Owner->BindingWindow();
    return S_OK;
}

STDMETHODIMP
LoadCallback::Redirect(LPCWSTR Url, VARIANT_BOOL *Cancel)
{
    if (!Cancel)
        return E_INVALIDARG;
    *Cancel = VARIANT_FALSE;
    if (Url)
        m_Url = WideToUtf8(Url);
    return S_OK;
}

STDMETHODIMP
LoadCallback::BeginningTransaction(LPCWSTR, LPCWSTR, DWORD, LPWSTR *Additional)
{
    if (!Additional)
        return E_INVALIDARG;
    *Additional = nullptr;
    if (!m_Post)
        return S_OK;
    std::wstring Header = L"Content-Type: " + Utf8ToWide(m_ContentType) + L"\r\n";
    size_t Size = (Header.size() + 1) * sizeof(WCHAR);
    *Additional = (LPWSTR)CoTaskMemAlloc(Size);
    if (!*Additional)
        return E_OUTOFMEMORY;
    memcpy(*Additional, Header.c_str(), Size);
    return S_OK;
}

STDMETHODIMP
LoadCallback::OnResponse(DWORD, LPCWSTR, LPCWSTR, LPWSTR *Additional)
{
    if (Additional)
        *Additional = nullptr;
    return S_OK;
}

void
LoadCallback::Abort()
{
    m_Done = true;
    if (m_Binding)
        m_Binding->Abort();
}

static bool
DocumentMime(PCWSTR ContentType)
{
    static const PCWSTR Types[] = { L"text/html", L"text/plain", L"application/xhtml+xml", L"text/xml", L"application/xml",
                                    L"image/svg+xml" };

    if (!*ContentType || !_wcsnicmp(ContentType, L"image/", 6))
        return true;
    for (PCWSTR Type : Types)
    {
        if (!_wcsicmp(ContentType, Type))
            return true;
    }
    return false;
}

void
Document::CommitNavigation(LoadCallback *Callback)
{
    IMoniker *Moniker = m_CommitMoniker;

    if (Callback != m_Loading || !Moniker)
        return;
    m_CommitMoniker = nullptr;
    if (m_Moniker && !m_PendingReplace)
        UpdateHistory();
    m_PendingReplace = false;
    SetMoniker(Moniker);
    Moniker->Release();
    m_Url = std::move(m_CommitUrl);
    m_CommitUrl.clear();
    ExecDocView37();
    if (m_NavigatedLoad && !m_ProgressQueued && m_UIHandler)
    {
        DOCHOSTUIINFO Info = {};

        Info.cbSize = sizeof(Info);
        if (SUCCEEDED(m_UIHandler->GetHostInfo(&Info)))
        {
            CoTaskMemFree(Info.pchHostCss);
            CoTaskMemFree(Info.pchHostNS);
        }
    }
}

void
Document::DropNavigation()
{
    if (m_CommitMoniker)
        m_CommitMoniker->Release();
    m_CommitMoniker = nullptr;
    m_CommitUrl.clear();
}

bool
Document::NavigateExternal(LoadCallback *Callback, PCWSTR ContentType, const std::string &Url)
{
    IOleCommandTarget *Target;
    IUnknown *Private = nullptr;
    IBindCtx *Context = nullptr;
    VARIANT Flags;
    HRESULT hr;

    assert(Callback && ContentType);
    if (m_Loading != Callback || DocumentMime(ContentType) || !m_DocObjectService)
        return false;
    AddRef();
    Target = ClientCommandTarget();
    if (Target)
    {
        Target->Exec(&CGID_ShellDocView, 62, 0, nullptr, nullptr);
        Target->Exec(&CGID_DocHostCmdPriv, DOCHOST_DOCCANNAVIGATE, 0, nullptr, nullptr);
        Target->Release();
    }
    V_VT(&Flags) = VT_I4;
    V_I4(&Flags) = navHyperlink;
    if (m_WebBrowser && SUCCEEDED(CreateBindCtx(0, &Context)))
    {
        std::wstring Wide = Utf8ToWide(Url);

        if (SUCCEEDED(m_WebBrowser->QueryInterface(IID_IWebBrowserPriv2IE8, (void **)&Private)) && Private)
        {
            IUri *Uri = nullptr;

            hr = CreateUri(Wide.c_str(), Uri_CREATE_ALLOW_IMPLICIT_FILE_SCHEME, 0, &Uri);
            if (SUCCEEDED(hr))
            {
                ((IWebBrowserPriv2IE9 *)Private)->NavigateWithBindCtx2(Uri, &Flags, nullptr, nullptr, nullptr, Context,
                                                                      nullptr, 0);
                Uri->Release();
            }
            Private->Release();
        }
        else if (SUCCEEDED(m_WebBrowser->QueryInterface(IID_IWebBrowserPriv, (void **)&Private)) && Private)
        {
            VARIANT Address;

            V_VT(&Address) = VT_BSTR;
            V_BSTR(&Address) = SysAllocString(Wide.c_str());
            if (V_BSTR(&Address))
                ((IWebBrowserPriv *)Private)->NavigateWithBindCtx(&Address, &Flags, nullptr, nullptr, nullptr, Context,
                                                                  nullptr);
            VariantClear(&Address);
            Private->Release();
        }
        Context->Release();
    }
    DropNavigation();
    m_NavigatedLoad = false;
    m_PendingReplace = false;
    m_Loading = nullptr;
    Callback->Release();
    if (m_State < READYSTATE_INTERACTIVE)
    {
        m_State = READYSTATE_INTERACTIVE;
        NotifyChanged(DISPID_READYSTATE);
        Raise([this]() {
            m_DispatchPoint.Fire(DISPID_HTMLDOCUMENTEVENTS_ONREADYSTATECHANGE, nullptr);
            FireEvent(m_EventsPoint, m_Events2Point, DISPID_HTMLDOCUMENTEVENTS_ONREADYSTATECHANGE, "readystatechange");
        });
    }
    if (m_DownloadState)
    {
        Target = ClientCommandTarget();
        if (Target)
        {
            VARIANT Progress;

            V_VT(&Progress) = VT_I4;
            V_I4(&Progress) = 0;
            Target->Exec(nullptr, OLECMDID_SETPROGRESSPOS, OLECMDEXECOPT_DONTPROMPTUSER, &Progress, nullptr);
            Target->Release();
        }
        SetDownloadState(0);
    }
    Release();
    return true;
}

void
Document::SetContentType(PCWSTR ContentType)
{
    std::string Name = MimeDisplayName(ContentType);

    assert(ContentType);
    if (!Name.empty())
        m_Info.MimeName = std::move(Name);
}

void
Document::ReadHeaders(IBinding *Binding)
{
    IWinInetHttpInfo *Http = nullptr;
    IWinInetInfo *Info = nullptr;
    char Buffer[256];
    char Certificate[4096];
    DWORD Size;

    Size = sizeof(Certificate) - 1;
    if (SUCCEEDED(Binding->QueryInterface(IID_IWinInetInfo, (void **)&Info)) && Info)
    {
        if (Info->QueryOption(INTERNET_OPTION_SECURITY_CERTIFICATE, Certificate, &Size) == S_OK && Size < sizeof(Certificate))
            m_Info.Security = AnsiBytes(std::string(Certificate, Size));
        Info->Release();
    }
    if (FAILED(Binding->QueryInterface(IID_IWinInetHttpInfo, (void **)&Http)) || !Http)
        return;
    Size = sizeof(Buffer) - 1;
    if (Http->QueryInfo(HTTP_QUERY_LAST_MODIFIED, Buffer, &Size, nullptr, nullptr) == S_OK && Size < sizeof(Buffer))
        m_Info.LastModified.assign(Buffer, Size);
    Size = sizeof(Buffer) - 1;
    if (Http->QueryInfo(HTTP_QUERY_CONTENT_LENGTH, Buffer, &Size, nullptr, nullptr) == S_OK && Size < sizeof(Buffer))
    {
        Buffer[Size] = 0;
        m_Info.FileSize = _atoi64(Buffer);
    }
    Http->Release();
}

bool
Document::ShowMessage(HWND Window, const std::wstring &Text, const std::wstring &Caption, UINT Type, LRESULT &Result)
{
    IDocHostShowUI *Show = nullptr;
    HRESULT hr;

    if (!m_Site || FAILED(m_Site->QueryInterface(IID_IDocHostShowUI, (void **)&Show)) || !Show)
        return false;
    hr = Show->ShowMessage(Window, (LPOLESTR)Text.c_str(), (LPOLESTR)Caption.c_str(), Type, nullptr, 0, &Result);
    Show->Release();
    return hr == S_OK;
}

bool
Document::ConfirmLeave(const std::wstring &Message)
{
    WCHAR Title[100] = L"";
    HMODULE Strings = LoadLibraryExW(L"shdoclc.dll", nullptr, LOAD_LIBRARY_AS_DATAFILE);
    bool Titled = Strings && LoadStringW(Strings, LNTWEB_MESSAGE_BOX_TITLE, Title, ARRAYSIZE(Title)) > 0;
    std::wstring Text = L"Are you sure you want to navigate away from this page?\n\n" + Message +
                        L"\n\nPress OK to continue, or Cancel to stay on the current page.";
    HWND Owner = m_View ? m_View : m_Parking;
    LRESULT Answer = 0;

    if (Strings)
        FreeLibrary(Strings);
    if (ShowMessage(Owner, Text, Title, MB_OKCANCEL | MB_ICONWARNING, Answer))
        return Answer == IDOK;
    if (!Titled)
        return true;
    return MessageBoxW(Owner, Text.c_str(), Title, MB_OKCANCEL | MB_ICONWARNING) == IDOK;
}

HWND
Document::BindingWindow() const
{
    return m_InPlaceActive ? m_View : m_Parking;
}

void
Document::StopLoading()
{
    LoadCallback *Loading = m_Loading;

    if (!Loading)
        return;
    m_Loading = nullptr;
    Loading->Abort();
    Loading->Release();
}

void
Document::LoadFinished(LoadCallback *Callback, HRESULT Result, const std::string &Data, const std::string &Url)
{
    if (Callback != m_Loading)
        return;
    CommitNavigation(Callback);
    m_Loading = nullptr;
    Callback->Release();
    if (FAILED(Result))
    {
        Trace("loading " + Url + " failed: " + std::to_string(Result));
        BeginLoad(LNTWEB_BLANK, Url);
        return;
    }
    BeginLoad(Data, Url);
}

void
Document::LoadData(const std::string &Html)
{
    StopLoading();
    m_Info = DocumentInfo();
    m_Info.MimeName = MimeDisplayName(L"text/html");
    m_HistoryLoad = false;
    if (FAILED(SetBlankMoniker()))
        Trace("cannot set the blank moniker");
    BeginLoad(Html, "about:blank");
}

HRESULT
Document::NavigateTo(const std::wstring &Url)
{
    Navigate(WideToUtf8(Url), std::string(), std::string(), false);
    return S_OK;
}

HRESULT
Document::SuperNavigate(BSTR Url, VARIANT *PostData, VARIANT *Headers, ULONG Flags)
{
    LPOLESTR Translated = nullptr;
    std::string Body, ContentType;
    bool Post = false;

    if (!Url)
        return E_INVALIDARG;
    if (Flags & ~7)
        Trace("SuperNavigate: unsupported flags " + std::to_string(Flags & ~7));
    if (Headers && V_VT(Headers) != VT_EMPTY && V_VT(Headers) != VT_ERROR)
    {
        if (V_VT(Headers) != VT_BSTR)
            return E_INVALIDARG;
        if (V_BSTR(Headers))
        {
            std::string Text = WideToUtf8(V_BSTR(Headers));
            size_t Start = 0;

            while (Start < Text.size())
            {
                size_t End = Text.find("\r\n", Start);
                std::string Line = Text.substr(Start, End == std::string::npos ? std::string::npos : End - Start);

                if (Line.size() > 13 && !_strnicmp(Line.c_str(), "Content-Type:", 13))
                {
                    size_t Value = Line.find_first_not_of(" \t", 13);

                    if (Value != std::string::npos)
                        ContentType = Line.substr(Value);
                }
                if (End == std::string::npos)
                    break;
                Start = End + 2;
            }
        }
    }
    if (PostData && V_VT(PostData) == (VT_ARRAY | VT_UI1) && V_ARRAY(PostData))
    {
        BYTE *Data = nullptr;

        if (SUCCEEDED(SafeArrayAccessData(V_ARRAY(PostData), (void **)&Data)))
        {
            Body.assign((const char *)Data, V_ARRAY(PostData)->rgsabound[0].cElements);
            SafeArrayUnaccessData(V_ARRAY(PostData));
            Post = true;
        }
    }
    if (m_UIHandler && m_UIHandler->TranslateUrl(0, Url, &Translated) != S_OK)
    {
        CoTaskMemFree(Translated);
        Translated = nullptr;
    }
    std::wstring Final = Translated ? Translated : Url;
    CoTaskMemFree(Translated);
    if ((Flags & 1) && m_DocObjectService)
    {
        BOOL Cancel = FALSE;

        m_DocObjectService->FireBeforeNavigate2(nullptr, Final.c_str(), 0x40, nullptr,
                                                Post ? (BYTE *)Body.data() : nullptr, Post ? (DWORD)Body.size() : 0,
                                                nullptr, TRUE, &Cancel);
        if (Cancel)
            return S_OK;
    }
    return NavigateUrl(Final, Post, std::move(Body), std::move(ContentType), (Flags & 2) != 0);
}

HRESULT
Document::NavigateUrl(const std::wstring &Url, bool Post, std::string &&Body, std::string &&ContentType,
                      bool Replace, bool FromHistory)
{
    IMoniker *Moniker = nullptr;
    HRESULT hr;

    if (!_wcsnicmp(Url.c_str(), L"javascript:", 11))
        return ScriptNavigate(Url);
    hr = CreateURLMoniker(nullptr, Url.substr(0, Url.find(L'#')).c_str(), &Moniker);
    if (FAILED(hr))
        return hr;
    if (!PostMessageW(m_Parking, WM_LNTWEB_LOADNAVIGATE, 0, 0))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        Moniker->Release();
        return hr;
    }
    QueryLoadAmbients();
    UpdateDoc(m_Moniker ? LNTWEB_UPDATE_TITLE | LNTWEB_UPDATE_UI : LNTWEB_UPDATE_TITLE);
    if (!FromHistory)
        ExecNavigateWindow();
    m_State = READYSTATE_LOADING;
    if (!FromHistory)
        CallDocView84();
    if (m_PendingNavigate)
        m_PendingNavigate->Release();
    m_PendingNavigate = Moniker;
    m_PendingReferrer = m_Url;
    m_PendingPost = Post;
    m_PendingReplace = Replace;
    m_PendingHistory = FromHistory;
    m_PendingAddress = WideToUtf8(Url);
    m_PendingBody = Post ? std::move(Body) : std::string();
    m_PendingContentType = !Post ? std::string()
                                 : ContentType.empty() ? "application/x-www-form-urlencoded" : std::move(ContentType);
    return S_OK;
}

void
Document::NavigateTask()
{
    IMoniker *Moniker = m_PendingNavigate;

    if (!Moniker)
        return;
    m_PendingNavigate = nullptr;
    AddRef();
    assert(m_BindMode == BindMode::Load);
    m_NextReferrer = std::move(m_PendingReferrer);
    m_AddressUrl = std::move(m_PendingAddress);
    m_HistoryLoad = m_PendingHistory;
    m_PendingHistory = false;
    if (m_HistoryLoad)
        m_NextNavigationType = 2;
    m_NextPost = m_PendingPost;
    m_NextBody = std::move(m_PendingBody);
    m_NextContentType = std::move(m_PendingContentType);
    m_PendingPost = false;
    m_BindMode = BindMode::Navigated;
    LoadMoniker(Moniker, nullptr);
    m_BindMode = BindMode::Load;
    m_NextPost = false;
    m_NextBody.clear();
    m_NextContentType.clear();
    Moniker->Release();
    Release();
}

bool
Document::TravelLogEntries(DWORD &Entries)
{
    if (!m_TravelLog)
        return false;
    Entries = m_TravelLog->CountEntries(m_BrowserService);
    return true;
}

bool
Document::IsMainLocation(const std::string &Target)
{
    ScriptValue Same;

    return Evaluate("(" + Target + ") === location", Same) && Same.Type == ScriptValue::Kind::Boolean && Same.Boolean;
}

void
Document::UpdateHistory()
{
    IOleCommandTarget *Target;
    VARIANT In;

    if (!m_WebBrowser)
        return;
    Target = ClientCommandTarget();
    if (!Target)
        return;
    V_VT(&In) = VT_I4;
    V_I4(&In) = 0;
    Target->Exec(&CGID_Explorer, 38, 0, &In, nullptr);
    Target->Release();
}

void
Document::TranslateHostUrl(std::wstring &Url)
{
    LPOLESTR Translated = nullptr;

    if (m_UIHandler && m_UIHandler->TranslateUrl(0, &Url[0], &Translated) == S_OK && Translated)
        Url = Translated;
    CoTaskMemFree(Translated);
}

HRESULT
Document::Refresh(DWORD Option, VARIANT *In, VARIANT *Out, bool AskHost)
{
    IOleCommandTarget *Target = AskHost ? ClientCommandTarget() : nullptr;

    if (Target)
    {
        HRESULT hr = Target->Exec(&CGID_DocHostCommandHandler, 2300, Option, In, Out);

        Target->Release();
        if (SUCCEEDED(hr))
            return S_OK;
    }
    return PostMessageW(m_Parking, WM_LNTWEB_REFRESH, 0, 0) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

HRESULT
Document::ScriptNavigate(const std::wstring &Url)
{
    assert(!_wcsnicmp(Url.c_str(), L"javascript:", 11));
    QueryLoadAmbients();
    ExecNavigateWindow();
    CallDocView84();
    m_NavigatedLoad = false;
    m_RefreshLoad = false;
    m_ScriptUrl = Url;
    QueueDownload(Url, true);
    return PostMessageW(m_Parking, WM_LNTWEB_SCRIPTURL, 0, 0) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

void
Document::ScriptUrlTask()
{
    IOleCommandTarget *Target;
    IHTMLWindow2 *Window = nullptr;
    std::wstring Code;
    BSTR Text, Language;
    VARIANT Result;

    if (m_ScriptUrl.empty())
        return;
    AddRef();
    Code = m_ScriptUrl.substr(11);
    m_ScriptUrl.clear();
    if (!Code.empty() && SUCCEEDED(UrlUnescapeW(&Code[0], nullptr, nullptr, URL_UNESCAPE_INPLACE)))
        Code.resize(wcslen(Code.c_str()));
    if (SUCCEEDED(get_parentWindow(&Window)) && Window)
    {
        Text = SysAllocString(Code.c_str());
        Language = SysAllocString(L"javascript");
        VariantInit(&Result);
        if (Text && Language)
            Window->execScript(Text, Language, &Result);
        VariantClear(&Result);
        SysFreeString(Text);
        SysFreeString(Language);
        Window->Release();
    }
    Target = ClientCommandTarget();
    if (Target)
    {
        VARIANT Progress;

        V_VT(&Progress) = VT_I4;
        V_I4(&Progress) = 0;
        Target->Exec(nullptr, OLECMDID_SETPROGRESSPOS, OLECMDEXECOPT_DONTPROMPTUSER, &Progress, nullptr);
        Target->Release();
    }
    SetDownloadState(0);
    Release();
}

HRESULT
Document::HostNavigate(const std::string &Target, BSTR Url, bool Replace)
{
    IServiceProvider *Services = nullptr;
    IHlinkFrame *Frame = nullptr;
    ScriptValue Resolved, Ignored;
    bool Browser = m_WebBrowser && m_DocObjectService;
    BOOL Cancel = FALSE;
    HRESULT hr = S_OK;

    if (!Url || !m_Site)
        return S_FALSE;
    if (!Browser)
    {
        if (FAILED(m_Site->QueryInterface(IID_IServiceProvider, (void **)&Services)) || !Services)
            return S_FALSE;
        if (FAILED(Services->QueryService(IID_IHlinkFrame, IID_IHlinkFrame, (void **)&Frame)))
            Frame = nullptr;
        Services->Release();
        if (!Frame)
            return S_FALSE;
        Frame->Release();
    }
    if (!Evaluate("__lntHostTarget(" + Target + ", " + Quote(WideToUtf8(Url)) + ")", Resolved) ||
        Resolved.Type != ScriptValue::Kind::String || Resolved.Text.empty())
        return S_FALSE;
    bool Fragment = Resolved.Text[0] == '#';
    if (Fragment && !Browser)
        return S_FALSE;
    std::wstring Wide = Utf8ToWide(Resolved.Text.substr(1));
    if (Fragment)
    {
        size_t Hash = Wide.find(L'#');
        std::wstring Base = Wide.substr(0, Hash);

        TranslateHostUrl(Base);
        Wide = Base + Wide.substr(Hash);
    }
    else
        TranslateHostUrl(Wide);
    if (!Browser)
    {
        Navigate(WideToUtf8(Wide), std::string(), std::string(), false);
        return S_OK;
    }
    AddRef();
    m_DocObjectService->FireBeforeNavigate2(nullptr, Wide.c_str(), 0x40, nullptr, nullptr, 0, nullptr, TRUE, &Cancel);
    if (!Cancel && Fragment)
    {
        IHTMLWindow2 *Window = nullptr;

        Evaluate(Target + ".href = " + Quote(WideToUtf8(Wide)), Ignored);
        m_Url = WideToUtf8(Wide);
        if (m_DocObjectService && SUCCEEDED(get_parentWindow(&Window)) && Window)
        {
            m_DocObjectService->FireNavigateComplete2(Window, 0);
            if (m_DocObjectService)
                m_DocObjectService->FireDocumentComplete(Window, 0);
            Window->Release();
        }
    }
    else if (!Cancel)
        hr = NavigateUrl(Wide, false, std::string(), std::string(), Replace);
    Release();
    return hr;
}

void
Document::Reload()
{
    LPOLESTR Name = nullptr;
    IBindCtx *Context = nullptr;
    bool Blank = true;

    if (m_Moniker && SUCCEEDED(CreateBindCtx(0, &Context)) && SUCCEEDED(m_Moniker->GetDisplayName(Context, nullptr, &Name)))
    {
        Blank = !_wcsicmp(Name, L"about:blank");
        CoTaskMemFree(Name);
    }
    if (Context)
        Context->Release();
    if (!Blank)
    {
        IMoniker *Moniker = m_Moniker;

        Moniker->AddRef();
        m_NextNavigationType = 1;
        m_AddressUrl = m_Url;
        assert(m_BindMode == BindMode::Load);
        m_BindMode = BindMode::Refresh;
        LoadMoniker(Moniker, nullptr);
        m_BindMode = BindMode::Load;
        Moniker->Release();
        return;
    }
    std::string Html = m_Html, Url = m_Url;
    StopLoading();
    m_Info.NavigationType = 1;
    BeginLoad(Html, Url);
}

void
Document::Raise(std::function<void()> &&Event)
{
    if (m_EventFreeze > 0)
    {
        m_Held.push_back(std::move(Event));
        return;
    }
    Event();
}

void
Document::FreezeEvents(bool Freeze)
{
    if (Freeze)
    {
        m_EventFreeze++;
        return;
    }
    if (m_EventFreeze <= 0)
        return;
    if (--m_EventFreeze)
        return;
    std::vector<std::function<void()>> Held = std::move(m_Held);
    m_Held.clear();
    AddRef();
    for (auto &Event : Held)
        Event();
    Release();
}

void
Document::Register(IMoniker *Moniker)
{
    IRunningObjectTable *Table = nullptr;
    IUnknown *Self = m_Outer ? m_Outer : static_cast<IUnknown *>(static_cast<IHTMLDocument2 *>(this));

    Revoke();
    if (!Moniker || FAILED(GetRunningObjectTable(0, &Table)))
        return;
    if (FAILED(Table->Register(0, Self, Moniker, &m_RotCookie)))
        m_RotCookie = 0;
    Table->Release();
}

void
Document::Revoke()
{
    IRunningObjectTable *Table = nullptr;
    DWORD Cookie = m_RotCookie;

    if (!Cookie)
        return;
    m_RotCookie = 0;
    if (SUCCEEDED(GetRunningObjectTable(0, &Table)))
    {
        Table->Revoke(Cookie);
        Table->Release();
    }
}

STDMETHODIMP
Document::SetMoniker(DWORD Which, IMoniker *Moniker)
{
    IMoniker **Slot;

    if (Which < OLEWHICHMK_CONTAINER || Which > OLEWHICHMK_OBJFULL)
        return E_INVALIDARG;
    Slot = &m_OleMonikers[Which - OLEWHICHMK_CONTAINER];
    if (Moniker)
        Moniker->AddRef();
    if (*Slot)
        (*Slot)->Release();
    *Slot = Moniker;
    if (Which != OLEWHICHMK_OBJFULL)
        return S_OK;
    if (!Moniker)
    {
        Revoke();
        return S_OK;
    }
    Register(Moniker);
    if (m_AdviseHolder)
        m_AdviseHolder->SendOnRename(Moniker);
    return S_OK;
}

STDMETHODIMP
Document::GetMoniker(DWORD Assign, DWORD Which, IMoniker **Moniker)
{
    if (!Moniker)
        return E_POINTER;
    *Moniker = nullptr;
    if (Which >= OLEWHICHMK_CONTAINER && Which <= OLEWHICHMK_OBJFULL && m_OleMonikers[Which - OLEWHICHMK_CONTAINER])
    {
        *Moniker = m_OleMonikers[Which - OLEWHICHMK_CONTAINER];
        (*Moniker)->AddRef();
        return S_OK;
    }
    if (m_Site)
        return m_Site->GetMoniker(Assign, Which, Moniker);
    return E_UNEXPECTED;
}

STDMETHODIMP
Document::InitFromData(IDataObject *Data, BOOL, DWORD)
{
    std::string Bytes, Html;

    if (!Data)
        return S_OK;
    if (ReadGlobal(Data, (CLIPFORMAT)RegisterClipboardFormatW(L"HTML Format"), Bytes) && HtmlFromClipboard(Bytes, Html))
        LoadData(Html);
    else if (ReadGlobal(Data, CF_UNICODETEXT, Bytes))
        LoadData("<html><head></head><body>" + EscapeHtml(WideBytes(Bytes)) + "</body></html>");
    else if (ReadGlobal(Data, CF_TEXT, Bytes))
        LoadData("<html><head></head><body>" + EscapeHtml(AnsiBytes(Bytes)) + "</body></html>");
    else
        return S_FALSE;
    return S_OK;
}

STDMETHODIMP
Document::GetClipboardData(DWORD, IDataObject **Data)
{
    ScriptValue Text, Html;
    SnapshotData *Snapshot;

    if (!Data)
        return E_POINTER;
    *Data = nullptr;
    if (!Evaluate("__lntText()", Text) || Text.Type != ScriptValue::Kind::String ||
        !Evaluate("document.body ? document.body.innerHTML : ''", Html) || Html.Type != ScriptValue::Kind::String)
    {
        return E_FAIL;
    }
    Snapshot = new (std::nothrow) SnapshotData;
    if (!Snapshot)
        return E_OUTOFMEMORY;
    std::wstring Wide = Utf8ToWide(Text.Text);
    Snapshot->Add(CF_UNICODETEXT, std::string((const char *)Wide.c_str(), (Wide.size() + 1) * sizeof(WCHAR)));
    int Count = WideCharToMultiByte(CP_ACP, 0, Wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string Ansi(Count > 0 ? Count : 1, '\0');
    if (Count > 0)
        WideCharToMultiByte(CP_ACP, 0, Wide.c_str(), -1, &Ansi[0], Count, nullptr, nullptr);
    Snapshot->Add(CF_TEXT, Ansi);
    Snapshot->Add((CLIPFORMAT)RegisterClipboardFormatW(L"HTML Format"), ClipboardHtml(Html.Text) + std::string(1, '\0'));
    *Data = Snapshot;
    return S_OK;
}

STDMETHODIMP
Document::EnumVerbs(IEnumOLEVERB **Verbs)
{
    if (!Verbs)
        return E_POINTER;
    *Verbs = new (std::nothrow) VerbEnum;
    return *Verbs ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
Document::GetUserType(DWORD Form, LPOLESTR *Type)
{
    static const WCHAR Default[] = L"HTML Document";

    if (!Type)
        return E_POINTER;
    *Type = nullptr;
    if (SUCCEEDED(OleRegGetUserType(CLSID_HTMLDocument, Form, Type)) && *Type)
        return S_OK;
    *Type = (LPOLESTR)CoTaskMemAlloc(sizeof(Default));
    if (!*Type)
        return E_OUTOFMEMORY;
    memcpy(*Type, Default, sizeof(Default));
    return S_OK;
}

STDMETHODIMP
Document::OnFrameWindowActivate(BOOL Activate)
{
    if (m_UIHandler)
        m_UIHandler->OnFrameWindowActivate(Activate);
    return S_OK;
}

STDMETHODIMP
TargetContainer::GetFramesContainer(IOleContainer **Container)
{
    if (!Container)
        return E_POINTER;
    return m_Owner->QueryInterface(IID_IOleContainer, (void **)Container);
}

STDMETHODIMP
Document::SetColorScheme(LOGPALETTE *Palette)
{
    if (!Palette || !Palette->palNumEntries)
        return E_INVALIDARG;
    size_t Size = FIELD_OFFSET(LOGPALETTE, palPalEntry) + Palette->palNumEntries * sizeof(PALETTEENTRY);
    m_Palette.assign((const BYTE *)Palette, (const BYTE *)Palette + Size);
    return S_OK;
}

STDMETHODIMP
Document::SetRectComplex(LPRECT View, LPRECT, LPRECT, LPRECT)
{
    if (!View)
        return E_INVALIDARG;
    return SetRect(View);
}

LRESULT CALLBACK
Document::FrameProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)
{
    Document *Self = (Document *)GetWindowLongPtrW(Hwnd, GWLP_USERDATA);

    switch (Message)
    {
        case WM_SIZE:
            if (Self && Self->m_View)
                MoveWindow(Self->m_View, 0, 0, LOWORD(LParam), HIWORD(LParam), TRUE);
            return 0;
        case WM_CLOSE:
            if (Self)
            {
                Self->CloseFrame();
                return 0;
            }
            break;
    }
    return DefWindowProcW(Hwnd, Message, WParam, LParam);
}

STDMETHODIMP
Document::Open()
{
    WNDCLASSEXW Class = { sizeof(Class) };
    BSTR Title = nullptr;
    RECT Client;
    int Width = m_Rect.right > m_Rect.left ? m_Rect.right - m_Rect.left : 640;
    int Height = m_Rect.bottom > m_Rect.top ? m_Rect.bottom - m_Rect.top : 480;

    if (m_OpenFrame)
    {
        SetForegroundWindow(m_OpenFrame);
        return S_OK;
    }
    if (!GetClassInfoExW(Module, LNTWEB_FRAME_CLASS, &Class))
    {
        Class.cbSize = sizeof(Class);
        Class.lpfnWndProc = FrameProc;
        Class.hInstance = Module;
        Class.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        Class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        Class.lpszClassName = LNTWEB_FRAME_CLASS;
        if (!RegisterClassExW(&Class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return HRESULT_FROM_WIN32(GetLastError());
    }
    InPlaceDeactivate();
    get_title(&Title);
    m_OpenFrame = CreateWindowExW(0, LNTWEB_FRAME_CLASS, Title ? Title : L"", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                  CW_USEDEFAULT, Width, Height, nullptr, nullptr, Module, nullptr);
    SysFreeString(Title);
    if (!m_OpenFrame)
        return HRESULT_FROM_WIN32(GetLastError());
    SetWindowLongPtrW(m_OpenFrame, GWLP_USERDATA, (LONG_PTR)this);
    AddRef();
    SetParent(m_View, m_OpenFrame);
    GetClientRect(m_OpenFrame, &Client);
    MoveWindow(m_View, 0, 0, Client.right, Client.bottom, FALSE);
    ShowWindow(m_View, SW_SHOW);
    ShowWindow(m_OpenFrame, SW_SHOWNORMAL);
    if (m_Site)
        m_Site->OnShowWindow(TRUE);
    return S_OK;
}

void
Document::CloseFrame()
{
    HWND Frame = m_OpenFrame;

    if (!Frame)
        return;
    m_OpenFrame = nullptr;
    ShowWindow(m_View, SW_HIDE);
    SetParent(m_View, m_Parking);
    SetWindowLongPtrW(Frame, GWLP_USERDATA, 0);
    DestroyWindow(Frame);
    if (m_Site)
        m_Site->OnShowWindow(FALSE);
    Release();
}

STDMETHODIMP
Document::SaveViewState(LPSTREAM Stream)
{
    DWORD Header[4];

    if (!Stream)
        return E_POINTER;
    Header[0] = LNTWEB_VIEW_STATE;
    Header[1] = 1;
    Header[2] = 0;
    Header[3] = (DWORD)(m_PendingScroll >= 0 ? m_PendingScroll : GetViewScroll(m_View));
    return Stream->Write(Header, sizeof(Header), nullptr);
}

STDMETHODIMP
Document::ApplyViewState(LPSTREAM Stream)
{
    DWORD Header[4] = {};
    ULONG Read = 0;
    HRESULT hr;

    if (!Stream)
        return E_POINTER;
    hr = Stream->Read(Header, sizeof(Header), &Read);
    if (FAILED(hr))
        return hr;
    if (Read != sizeof(Header) || Header[0] != LNTWEB_VIEW_STATE || Header[1] != 1 || (LONG)Header[3] < 0)
        return E_INVALIDARG;
    ApplyScroll((int)Header[3]);
    return S_OK;
}

void
Document::ApplyScroll(int Y)
{
    assert(Y >= 0);
    if (m_State == READYSTATE_COMPLETE && !m_Pending && !m_Loading)
    {
        m_PendingScroll = -1;
        SetViewScroll(m_View, Y);
        return;
    }
    m_PendingScroll = Y;
}

STDMETHODIMP
Document::GetSizeMax(ULARGE_INTEGER *Size)
{
    std::string Text;
    HRESULT hr;

    if (!Size)
        return E_POINTER;
    hr = Markup(Text);
    if (FAILED(hr))
        return hr;
    Size->QuadPart = Text.size();
    return S_OK;
}

HRESULT
Document::Markup(std::string &Text)
{
    ScriptValue Found;

    if (!Evaluate("document.documentElement ? document.documentElement.outerHTML : ''", Found) ||
        Found.Type != ScriptValue::Kind::String)
    {
        return E_FAIL;
    }
    Text = Found.Text;
    return S_OK;
}

STDMETHODIMP
Document::Save(IMoniker *Moniker, LPBC Context, BOOL Remember)
{
    IMoniker *Target = Moniker ? Moniker : m_Moniker;
    IBindCtx *Bind = Context;
    IStream *Stream = nullptr;
    LPOLESTR Name = nullptr;
    std::string Text;
    HRESULT hr;

    if (!Target)
        return E_INVALIDARG;
    hr = Markup(Text);
    if (FAILED(hr))
        return hr;
    if (Bind)
        Bind->AddRef();
    else if (FAILED(hr = CreateBindCtx(0, &Bind)))
        return hr;
    hr = Target->GetDisplayName(Bind, nullptr, &Name);
    if (SUCCEEDED(hr))
    {
        WCHAR Path[MAX_PATH];
        DWORD Size = ARRAYSIZE(Path);

        if (!PathIsURLW(Name))
            hr = WriteTextFile(Name, Text);
        else if (UrlIsW(Name, URLIS_FILEURL) && SUCCEEDED(PathCreateFromUrlW(Name, Path, &Size, 0)))
            hr = WriteTextFile(Path, Text);
        else
        {
            hr = Target->BindToStorage(Bind, nullptr, IID_IStream, (void **)&Stream);
            if (SUCCEEDED(hr) && Stream)
            {
                ULONG Written = 0;

                hr = Stream->Write(Text.data(), (ULONG)Text.size(), &Written);
                if (SUCCEEDED(hr) && Written != Text.size())
                    hr = STG_E_MEDIUMFULL;
                Stream->Release();
            }
            else if (SUCCEEDED(hr))
            {
                hr = E_FAIL;
            }
        }
        CoTaskMemFree(Name);
    }
    Bind->Release();
    if (SUCCEEDED(hr) && Remember && Moniker)
        SetMoniker(Moniker);
    return hr;
}

STDMETHODIMP
Document::SaveCompleted(IMoniker *Moniker, LPBC)
{
    if (Moniker)
        SetMoniker(Moniker);
    return S_OK;
}

STDMETHODIMP
Document::put_URL(BSTR Value)
{
    WCHAR Combined[L_MAX_URL_LENGTH];
    DWORD Size = ARRAYSIZE(Combined);
    std::wstring Base = Utf8ToWide(m_Url);

    if (!Value || !*Value)
        return E_INVALIDARG;
    if (FAILED(UrlCombineW(Base.c_str(), Value, Combined, &Size, 0)))
        return NavigateTo(Value);
    return NavigateTo(Combined);
}

HlinkTarget::~HlinkTarget()
{
    if (m_Context)
        m_Context->Release();
}

STDMETHODIMP
HlinkTarget::SetBrowseContext(IHlinkBrowseContext *Context)
{
    if (Context)
        Context->AddRef();
    if (m_Context)
        m_Context->Release();
    m_Context = Context;
    return S_OK;
}

STDMETHODIMP
HlinkTarget::GetBrowseContext(IHlinkBrowseContext **Context)
{
    if (!Context)
        return E_POINTER;
    *Context = m_Context;
    if (!m_Context)
        return E_FAIL;
    m_Context->AddRef();
    return S_OK;
}

STDMETHODIMP
OleControl::GetControlInfo(CONTROLINFO *Info)
{
    ScriptValue Keys;
    std::vector<ACCEL> Table;

    if (!Info)
        return E_POINTER;
    if (m_Owner->Evaluate("__lntAccessKeys()", Keys) && Keys.Type == ScriptValue::Kind::String)
    {
        for (char Key : Keys.Text)
        {
            if ((Key >= 'A' && Key <= 'Z') || (Key >= '0' && Key <= '9'))
                Table.push_back({ (BYTE)(FALT | FVIRTKEY), (WORD)Key, (WORD)Table.size() });
        }
    }
    if (m_Owner->m_Accel)
    {
        DestroyAcceleratorTable(m_Owner->m_Accel);
        m_Owner->m_Accel = nullptr;
    }
    if (!Table.empty())
    {
        m_Owner->m_Accel = CreateAcceleratorTableW(Table.data(), (int)Table.size());
        if (!m_Owner->m_Accel)
            return HRESULT_FROM_WIN32(GetLastError());
    }
    Info->hAccel = m_Owner->m_Accel;
    Info->cAccel = (USHORT)Table.size();
    Info->dwFlags = 0;
    return S_OK;
}

STDMETHODIMP
OleControl::OnMnemonic(MSG *Message)
{
    ScriptValue Done;
    WCHAR Key;

    if (!Message)
        return E_INVALIDARG;
    if (Message->message != WM_SYSKEYDOWN && Message->message != WM_SYSCHAR)
        return S_FALSE;
    Key = (WCHAR)(UINT_PTR)CharUpperW((LPWSTR)(UINT_PTR)(WCHAR)Message->wParam);
    if (!((Key >= L'A' && Key <= L'Z') || (Key >= L'0' && Key <= L'9')))
        return S_FALSE;
    if (!m_Owner->Evaluate("__lntAccess(" + Quote(std::string(1, (char)Key)) + ")", Done) ||
        Done.Type != ScriptValue::Kind::Boolean || !Done.Boolean)
    {
        return S_FALSE;
    }
    return S_OK;
}

STDMETHODIMP
OleControl::FreezeEvents(BOOL Freeze)
{
    m_Owner->FreezeEvents(Freeze != FALSE);
    return S_OK;
}

STDMETHODIMP
ViewObject::Freeze(DWORD Aspect, LONG, void *, DWORD *Key)
{
    RECT Client = {};
    HDC Screen, Memory;
    HGDIOBJ Old;

    if (Aspect != DVASPECT_CONTENT)
        return DV_E_DVASPECT;
    if (!Key)
        return E_INVALIDARG;
    if (m_FrozenKey)
    {
        *Key = m_FrozenKey;
        return VIEW_S_ALREADY_FROZEN;
    }
    if (m_Owner->View())
        GetClientRect(m_Owner->View(), &Client);
    m_FrozenSize.cx = std::max<LONG>(Client.right, 1);
    m_FrozenSize.cy = std::max<LONG>(Client.bottom, 1);
    Screen = GetDC(nullptr);
    Memory = CreateCompatibleDC(Screen);
    m_Frozen = Memory ? CreateCompatibleBitmap(Screen, m_FrozenSize.cx, m_FrozenSize.cy) : nullptr;
    ReleaseDC(nullptr, Screen);
    if (!m_Frozen)
    {
        if (Memory)
            DeleteDC(Memory);
        return E_OUTOFMEMORY;
    }
    Old = SelectObject(Memory, m_Frozen);
    RECT Area = { 0, 0, m_FrozenSize.cx, m_FrozenSize.cy };
    m_Owner->Draw(Memory, Area);
    SelectObject(Memory, Old);
    DeleteDC(Memory);
    if (!++m_LastKey)
        ++m_LastKey;
    m_FrozenKey = m_LastKey;
    *Key = m_FrozenKey;
    return S_OK;
}

STDMETHODIMP
ViewObject::Unfreeze(DWORD Key)
{
    if (!m_FrozenKey || Key != m_FrozenKey)
        return OLE_E_NOCONNECTION;
    m_FrozenKey = 0;
    if (m_Frozen)
    {
        DeleteObject(m_Frozen);
        m_Frozen = nullptr;
    }
    return S_OK;
}

bool
ViewObject::DrawFrozen(HDC Dc, const RECT &Bounds)
{
    HDC Memory;
    HGDIOBJ Old;

    if (!m_FrozenKey || !m_Frozen)
        return false;
    Memory = CreateCompatibleDC(Dc);
    if (!Memory)
        return false;
    Old = SelectObject(Memory, m_Frozen);
    SetStretchBltMode(Dc, COLORONCOLOR);
    StretchBlt(Dc, Bounds.left, Bounds.top, Bounds.right - Bounds.left, Bounds.bottom - Bounds.top, Memory, 0, 0,
               m_FrozenSize.cx, m_FrozenSize.cy, SRCCOPY);
    SelectObject(Memory, Old);
    DeleteDC(Memory);
    return true;
}

STDMETHODIMP
ViewObject::GetNaturalExtent(DWORD Aspect, LONG, DVTARGETDEVICE *, HDC, DVEXTENTINFO *Info, LPSIZEL Size)
{
    SIZE Pixels = {};
    int Dpi = 0;

    if (Aspect != DVASPECT_CONTENT)
        return E_FAIL;
    if (!Info || !Size || Info->cb < sizeof(DVEXTENTINFO))
        return E_INVALIDARG;
    if (!GetViewContentSize(m_Owner->View(), &Pixels, &Dpi))
        return E_FAIL;
    if (Dpi <= 0)
        Dpi = 96;
    Size->cx = MulDiv(Pixels.cx, 2540, Dpi);
    Size->cy = MulDiv(Pixels.cy, 2540, Dpi);
    return S_OK;
}

}

using namespace lntweb;

static HRESULT
CreateDocument(IUnknown *Outer, REFIID Iid, void **Object, bool Mhtml)
{
    Document *Created;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (Outer && !IsEqualIID(Iid, IID_IUnknown))
        return E_INVALIDARG;
    Trace("create document for " + GuidText(Iid) + " on thread " + std::to_string(GetCurrentThreadId()) +
          " (" + std::to_string(sizeof(void *) * 8) + "-bit)");
    Created = new (std::nothrow) Document(Outer);
    if (!Created)
        return E_OUTOFMEMORY;
    if (Mhtml)
        Created->SetMhtml();
    if (!Created->Initialize())
    {
        Created->InnerRelease();
        return E_FAIL;
    }
    if (Outer)
    {
        *Object = Created->Inner();
        return S_OK;
    }
    hr = Created->QueryInterface(Iid, Object);
    Created->Release();
    return hr;
}

extern "C" HRESULT WINAPI
LntWebCreateDocument(IUnknown *Outer, REFIID Iid, void **Object)
{
    return CreateDocument(Outer, Iid, Object, false);
}

extern "C" HRESULT WINAPI
LntWebCreateMhtmlDocument(IUnknown *Outer, REFIID Iid, void **Object)
{
    return CreateDocument(Outer, Iid, Object, true);
}

HRESULT
lntweb::CreateFrameDocument(IUnknown *Parent, REFIID Iid, void **Object)
{
    IHTMLWindow2 *Window = nullptr;
    Document *Created;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    Created = new (std::nothrow) Document(nullptr);
    if (!Created)
        return E_OUTOFMEMORY;
    if (!Created->Initialize())
    {
        Created->InnerRelease();
        return E_FAIL;
    }
    if (Parent && SUCCEEDED(Parent->QueryInterface(IID_IHTMLWindow2, (void **)&Window)))
    {
        Created->SetFrameParent(Window);
        Window->Release();
    }
    hr = Created->QueryInterface(Iid, Object);
    Created->Release();
    return hr;
}
