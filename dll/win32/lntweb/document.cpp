/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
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
#include <urlmon.h>
#include <cfloat>
#include <cstdio>

#include "stubs.h"

#define LNTWEB_DOCUMENT_CLASS L"LiberNTWebDocument"
#define WM_LNTWEB_START (WM_APP + 0x110)
#define LNTWEB_DISPID_BASE 1000
#define LNTWEB_BLANK "<html><head></head><body></body></html>"

namespace lntweb
{

static const GUID IID_LntWebObject = { 0x7d3c5a8e, 0x4b2f, 0x4e61, { 0x9a, 0x1d, 0x3e, 0x5b, 0x7c, 0x20, 0x91, 0x4f } };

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

static BOOL CALLBACK
FetchUrl(PVOID, PCSTR Url, PSTR *Data, SIZE_T *Length)
{
    IStream *Stream = nullptr;
    std::string Content;
    char Buffer[16384];
    ULONG Read;

    if (FAILED(URLOpenBlockingStreamA(nullptr, Url, &Stream, 0, nullptr)) || !Stream)
        return FALSE;
    while (SUCCEEDED(Stream->Read(Buffer, sizeof(Buffer), &Read)) && Read)
        Content.append(Buffer, Read);
    Stream->Release();
    *Data = (PSTR)HeapAlloc(GetProcessHeap(), 0, Content.size() + 1);
    if (!*Data)
        return FALSE;
    memcpy(*Data, Content.data(), Content.size());
    (*Data)[Content.size()] = '\0';
    *Length = Content.size();
    return TRUE;
}

static VOID CALLBACK
FreeData(PVOID, PSTR Data)
{
    HeapFree(GetProcessHeap(), 0, Data);
}

static std::string
ReadStream(IStream *Stream)
{
    std::string Content;
    char Buffer[16384];
    ULONG Read;

    while (SUCCEEDED(Stream->Read(Buffer, sizeof(Buffer), &Read)) && Read)
        Content.append(Buffer, Read);
    return Content;
}

static std::string
DecodeText(const std::string &Data)
{
    if (Data.size() >= 3 && !memcmp(Data.data(), "\xEF\xBB\xBF", 3))
        return Data.substr(3);
    if (Data.size() >= 2 && !memcmp(Data.data(), "\xFF\xFE", 2))
        return WideToUtf8(std::wstring((const wchar_t *)(Data.data() + 2), (Data.size() - 2) / sizeof(wchar_t)));
    return Data;
}

class Document;

class Element : public StubIHTMLElement
{
public:
    Element(Document *Owner, double Handle);
    virtual ~Element();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *,
                        UINT *) override;

    STDMETHODIMP get_innerHTML(BSTR *Value) override { return GetString("innerHTML", Value); }
    STDMETHODIMP put_innerHTML(BSTR Value) override { return PutString("innerHTML", Value); }
    STDMETHODIMP get_innerText(BSTR *Value) override { return GetString("textContent", Value); }
    STDMETHODIMP put_innerText(BSTR Value) override { return PutString("textContent", Value); }
    STDMETHODIMP get_outerHTML(BSTR *Value) override { return GetString("outerHTML", Value); }
    STDMETHODIMP get_tagName(BSTR *Value) override { return GetString("tagName", Value); }
    STDMETHODIMP get_id(BSTR *Value) override { return GetString("id", Value); }
    STDMETHODIMP put_id(BSTR Value) override { return PutString("id", Value); }
    STDMETHODIMP get_className(BSTR *Value) override { return GetString("className", Value); }
    STDMETHODIMP put_className(BSTR Value) override { return PutString("className", Value); }
    STDMETHODIMP click() override;

    double Handle() const { return m_Handle; }

private:
    std::string Target() const;
    HRESULT GetString(const char *Name, BSTR *Value);
    HRESULT PutString(const char *Name, BSTR Value);

    LONG m_Refs = 1;
    Document *m_Owner;
    double m_Handle;
};

class Window : public StubIHTMLWindow2
{
public:
    explicit Window(Document *Owner);
    virtual ~Window();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *,
                        UINT *) override;

    STDMETHODIMP get_document(IHTMLDocument2 **Value) override;
    STDMETHODIMP execScript(BSTR Code, BSTR Language, VARIANT *Result) override;
    STDMETHODIMP get_external(IDispatch **Value) override;

private:
    LONG m_Refs = 1;
    Document *m_Owner;
};

class ConnectionPoint : public IConnectionPoint
{
public:
    explicit ConnectionPoint(Document *Owner) : m_Owner(Owner) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetConnectionInterface(IID *Iid) override;
    STDMETHODIMP GetConnectionPointContainer(IConnectionPointContainer **Container) override;
    STDMETHODIMP Advise(IUnknown *Sink, DWORD *Cookie) override;
    STDMETHODIMP Unadvise(DWORD Cookie) override;
    STDMETHODIMP EnumConnections(IEnumConnections **Connections) override;

private:
    Document *m_Owner;
};

class Document : public StubIHTMLDocument2,
                 public StubIHTMLDocument3,
                 public IOleObject,
                 public IOleDocument,
                 public IOleDocumentView,
                 public IOleInPlaceObjectWindowless,
                 public IOleInPlaceActiveObject,
                 public IPersistStreamInit,
                 public IPersistMoniker,
                 public IConnectionPointContainer,
                 public ViewSink
{
public:
    Document();
    virtual ~Document();
    bool Initialize();

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override;

    STDMETHODIMP GetTypeInfoCount(UINT *Count) override;
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) override;
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override;
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *,
                        UINT *) override;

    STDMETHODIMP get_Script(IDispatch **Value) override;
    STDMETHODIMP get_body(IHTMLElement **Value) override;
    STDMETHODIMP get_title(BSTR *Value) override;
    STDMETHODIMP put_title(BSTR Value) override;
    STDMETHODIMP get_readyState(BSTR *Value) override;
    STDMETHODIMP get_parentWindow(IHTMLWindow2 **Value) override;
    STDMETHODIMP get_URL(BSTR *Value) override;
    STDMETHODIMP getElementById(BSTR Id, IHTMLElement **Value) override;
    STDMETHODIMP get_documentElement(IHTMLElement **Value) override;

    STDMETHODIMP SetClientSite(IOleClientSite *Site) override;
    STDMETHODIMP GetClientSite(IOleClientSite **Site) override;
    STDMETHODIMP SetHostNames(LPCOLESTR, LPCOLESTR) override { return S_OK; }
    STDMETHODIMP Close(DWORD) override;
    STDMETHODIMP SetMoniker(DWORD, IMoniker *) override { return E_NOTIMPL; }
    STDMETHODIMP GetMoniker(DWORD, DWORD, IMoniker **Moniker) override;
    STDMETHODIMP InitFromData(IDataObject *, BOOL, DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP GetClipboardData(DWORD, IDataObject **Data) override;
    STDMETHODIMP DoVerb(LONG Verb, LPMSG, IOleClientSite *ActiveSite, LONG, HWND, LPCRECT Rect) override;
    STDMETHODIMP EnumVerbs(IEnumOLEVERB **Verbs) override;
    STDMETHODIMP Update() override { return S_OK; }
    STDMETHODIMP IsUpToDate() override { return S_OK; }
    STDMETHODIMP GetUserClassID(CLSID *Clsid) override;
    STDMETHODIMP GetUserType(DWORD, LPOLESTR *Type) override;
    STDMETHODIMP SetExtent(DWORD, SIZEL *) override { return E_NOTIMPL; }
    STDMETHODIMP GetExtent(DWORD, SIZEL *) override { return E_NOTIMPL; }
    STDMETHODIMP Advise(IAdviseSink *, DWORD *Cookie) override;
    STDMETHODIMP Unadvise(DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP EnumAdvise(IEnumSTATDATA **Advise) override;
    STDMETHODIMP GetMiscStatus(DWORD, DWORD *Status) override;
    STDMETHODIMP SetColorScheme(LOGPALETTE *) override { return E_NOTIMPL; }

    STDMETHODIMP CreateView(IOleInPlaceSite *Site, IStream *State, DWORD, IOleDocumentView **View) override;
    STDMETHODIMP GetDocMiscStatus(DWORD *Status) override;
    STDMETHODIMP EnumViews(IEnumOleDocumentViews **Views, IOleDocumentView **View) override;

    STDMETHODIMP SetInPlaceSite(IOleInPlaceSite *Site) override;
    STDMETHODIMP GetInPlaceSite(IOleInPlaceSite **Site) override;
    STDMETHODIMP GetDocument(IUnknown **Unknown) override;
    STDMETHODIMP SetRect(LPRECT Rect) override;
    STDMETHODIMP GetRect(LPRECT Rect) override;
    STDMETHODIMP SetRectComplex(LPRECT, LPRECT, LPRECT, LPRECT) override { return E_NOTIMPL; }
    STDMETHODIMP Show(BOOL Visible) override;
    STDMETHODIMP UIActivate(BOOL Activate) override;
    STDMETHODIMP Open() override { return E_NOTIMPL; }
    STDMETHODIMP CloseView(DWORD) override;
    STDMETHODIMP SaveViewState(LPSTREAM) override { return E_NOTIMPL; }
    STDMETHODIMP ApplyViewState(LPSTREAM) override { return E_NOTIMPL; }
    STDMETHODIMP Clone(IOleInPlaceSite *, IOleDocumentView **View) override;

    STDMETHODIMP GetWindow(HWND *Window) override;
    STDMETHODIMP ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP InPlaceDeactivate() override;
    STDMETHODIMP UIDeactivate() override;
    STDMETHODIMP SetObjectRects(LPCRECT Position, LPCRECT) override;
    STDMETHODIMP ReactivateAndUndo() override { return E_NOTIMPL; }
    STDMETHODIMP OnWindowMessage(UINT, WPARAM, LPARAM, LRESULT *) override { return S_FALSE; }
    STDMETHODIMP GetDropTarget(IDropTarget **Target) override;

    STDMETHODIMP TranslateAccelerator(LPMSG) override { return S_FALSE; }
    STDMETHODIMP OnFrameWindowActivate(BOOL) override { return S_OK; }
    STDMETHODIMP OnDocWindowActivate(BOOL) override { return S_OK; }
    STDMETHODIMP ResizeBorder(LPCRECT, IOleInPlaceUIWindow *, BOOL) override { return S_OK; }
    STDMETHODIMP EnableModeless(BOOL) override { return S_OK; }

    STDMETHODIMP GetClassID(CLSID *Clsid) override;
    STDMETHODIMP IsDirty() override { return S_FALSE; }
    STDMETHODIMP Load(LPSTREAM Stream) override;
    STDMETHODIMP Save(LPSTREAM, BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP GetSizeMax(ULARGE_INTEGER *) override { return E_NOTIMPL; }
    STDMETHODIMP InitNew() override;

    STDMETHODIMP Load(BOOL, IMoniker *Moniker, LPBC, DWORD) override;
    STDMETHODIMP Save(IMoniker *, LPBC, BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP SaveCompleted(IMoniker *, LPBC) override { return E_NOTIMPL; }
    STDMETHODIMP GetCurMoniker(IMoniker **Moniker) override;

    STDMETHODIMP EnumConnectionPoints(IEnumConnectionPoints **Points) override;
    STDMETHODIMP FindConnectionPoint(REFIID Iid, IConnectionPoint **Point) override;

    HRESULT AdviseSink(IUnknown *Sink, DWORD *Cookie);
    HRESULT UnadviseSink(DWORD Cookie);

    void External(ExternalCall &Call) override;
    void StateChanged(const std::string &State) override;

    bool Evaluate(const std::string &Code, ScriptValue &Result);
    HRESULT DynamicIds(const std::string &Target, LPOLESTR *Names, UINT Count, DISPID *Ids);
    HRESULT DynamicInvoke(const std::string &Target, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result);
    HRESULT ToVariant(const ScriptValue &Value, VARIANT *Result);
    HRESULT ToElement(const ScriptValue &Value, IHTMLElement **Result);
    IDispatch *External();
    void WindowGone() { m_Window = nullptr; }
    void Start();

private:
    static LRESULT CALLBACK ParkingProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam);

    std::string Literal(const VARIANT &Value);
    ScriptValue FromVariant(const VARIANT &Value);
    HRESULT GetString(const std::string &Code, BSTR *Value);
    void BeginLoad(const std::string &Data, const std::string &Url);
    void SetState(READYSTATE State);
    HRESULT Activate(IOleInPlaceSite *Site, LPCRECT Rect, bool UI);
    void ReleaseSite();

    LONG m_Refs = 1;
    ConnectionPoint m_Point{ this };
    HWND m_Parking = nullptr;
    HWND m_View = nullptr;
    IOleClientSite *m_Site = nullptr;
    IDocHostUIHandler *m_UIHandler = nullptr;
    IOleInPlaceSite *m_ViewSite = nullptr;
    IOleInPlaceSite *m_ActiveSite = nullptr;
    IOleInPlaceFrame *m_Frame = nullptr;
    IOleInPlaceUIWindow *m_UIWindow = nullptr;
    Window *m_Window = nullptr;
    RECT m_Rect = {};
    bool m_InPlaceActive = false;
    bool m_UIActive = false;
    bool m_Pending = false;
    std::string m_Html;
    std::string m_Url = "about:blank";
    READYSTATE m_State = READYSTATE_UNINITIALIZED;
    std::vector<std::pair<DWORD, IPropertyNotifySink *>> m_Sinks;
    DWORD m_NextCookie = 1;
    std::vector<std::string> m_Names;
};

Element::Element(Document *Owner, double Handle) : m_Owner(Owner), m_Handle(Handle)
{
    m_Owner->AddRef();
}

Element::~Element()
{
    m_Owner->Release();
}

STDMETHODIMP
Element::QueryInterface(REFIID Iid, void **Object)
{
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IHTMLElement) ||
        IsEqualIID(Iid, IID_LntWebObject))
    {
        *Object = static_cast<IHTMLElement *>(this);
    }
    if (!*Object)
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
Element::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
Element::GetTypeInfoCount(UINT *Count)
{
    *Count = 0;
    return S_OK;
}

STDMETHODIMP
Element::GetTypeInfo(UINT, LCID, ITypeInfo **Info)
{
    *Info = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Element::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    return m_Owner->DynamicIds(Target(), Names, Count, Ids);
}

STDMETHODIMP
Element::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *, UINT *)
{
    return m_Owner->DynamicInvoke(Target(), Id, Flags, Params, Result);
}

STDMETHODIMP
Element::click()
{
    ScriptValue Value;

    return m_Owner->Evaluate(Target() + ".click()", Value) && Value.Type != ScriptValue::Kind::Error ? S_OK : E_FAIL;
}

std::string
Element::Target() const
{
    return "__lntDeref(" + NumberLiteral(m_Handle) + ")";
}

HRESULT
Element::GetString(const char *Name, BSTR *Value)
{
    ScriptValue Found;

    if (!Value)
        return E_POINTER;
    *Value = nullptr;
    if (!m_Owner->Evaluate(Target() + "." + Name, Found) || Found.Type == ScriptValue::Kind::Error)
        return E_FAIL;
    if (Found.Type == ScriptValue::Kind::String)
        *Value = ToBstr(Found.Text);
    return S_OK;
}

HRESULT
Element::PutString(const char *Name, BSTR Value)
{
    ScriptValue Found;
    std::string Text = Value ? WideToUtf8(Value) : std::string();

    if (!m_Owner->Evaluate(Target() + "." + Name + " = " + Quote(Text), Found) ||
        Found.Type == ScriptValue::Kind::Error)
    {
        return E_FAIL;
    }
    return S_OK;
}

Window::Window(Document *Owner) : m_Owner(Owner)
{
    m_Owner->AddRef();
}

Window::~Window()
{
    m_Owner->WindowGone();
    m_Owner->Release();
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
    if (!*Object)
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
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
    *Count = 0;
    return S_OK;
}

STDMETHODIMP
Window::GetTypeInfo(UINT, LCID, ITypeInfo **Info)
{
    *Info = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Window::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    return m_Owner->DynamicIds("globalThis", Names, Count, Ids);
}

STDMETHODIMP
Window::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *, UINT *)
{
    return m_Owner->DynamicInvoke("globalThis", Id, Flags, Params, Result);
}

STDMETHODIMP
Window::get_document(IHTMLDocument2 **Value)
{
    if (!Value)
        return E_POINTER;
    return m_Owner->QueryInterface(IID_IHTMLDocument2, (void **)Value);
}

STDMETHODIMP
Window::execScript(BSTR Code, BSTR Language, VARIANT *Result)
{
    ScriptValue Value;

    if (Language && *Language && _wcsicmp(Language, L"javascript") && _wcsicmp(Language, L"jscript"))
        return E_INVALIDARG;
    if (Result)
        VariantInit(Result);
    if (!m_Owner->Evaluate(Code ? WideToUtf8(Code) : std::string(), Value))
        return E_FAIL;
    return Value.Type == ScriptValue::Kind::Error ? DISP_E_EXCEPTION : S_OK;
}

STDMETHODIMP
Window::get_external(IDispatch **Value)
{
    if (!Value)
        return E_POINTER;
    *Value = m_Owner->External();
    return S_OK;
}

Document::Document() = default;

Document::~Document()
{
    for (auto &Sink : m_Sinks)
        Sink.second->Release();
    if (m_View)
    {
        SetViewSink(m_View, nullptr);
        DestroyWindow(m_View);
    }
    if (m_Parking)
    {
        SetWindowLongPtrW(m_Parking, GWLP_USERDATA, 0);
        DestroyWindow(m_Parking);
    }
    ReleaseSite();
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
    Host.Free = FreeData;
    m_View = LntWebCreate(m_Parking, 1, &Host);
    if (!m_View)
        return false;
    ShowWindow(m_View, SW_HIDE);
    SetViewSink(m_View, this);
    return true;
}

LRESULT CALLBACK
Document::ParkingProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)
{
    Document *Self = (Document *)GetWindowLongPtrW(Hwnd, GWLP_USERDATA);

    if (Message == WM_LNTWEB_START)
    {
        if (Self)
            Self->Start();
        return 0;
    }
    return DefWindowProcW(Hwnd, Message, WParam, LParam);
}

STDMETHODIMP
Document::QueryInterface(REFIID Iid, void **Object)
{
    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IDispatch) || IsEqualIID(Iid, IID_IHTMLDocument) ||
        IsEqualIID(Iid, IID_IHTMLDocument2))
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
    if (!*Object)
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG)
Document::Release()
{
    LONG Refs = InterlockedDecrement(&m_Refs);

    if (!Refs)
        delete this;
    return Refs;
}

STDMETHODIMP
Document::GetTypeInfoCount(UINT *Count)
{
    *Count = 0;
    return S_OK;
}

STDMETHODIMP
Document::GetTypeInfo(UINT, LCID, ITypeInfo **Info)
{
    *Info = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
{
    return DynamicIds("document", Names, Count, Ids);
}

STDMETHODIMP
Document::Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *, UINT *)
{
    if (Id == DISPID_READYSTATE && (Flags & DISPATCH_PROPERTYGET))
    {
        if (!Result)
            return E_POINTER;
        V_VT(Result) = VT_I4;
        V_I4(Result) = m_State;
        return S_OK;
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

    if (!Evaluate("document.title = " + Quote(Value ? WideToUtf8(Value) : std::string()), Found) ||
        Found.Type == ScriptValue::Kind::Error)
    {
        return E_FAIL;
    }
    return S_OK;
}

STDMETHODIMP
Document::get_URL(BSTR *Value)
{
    return GetString("document.URL", Value);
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
    if (Site == m_Site)
        return S_OK;
    if (!Site)
        InPlaceDeactivate();
    if (m_UIHandler)
    {
        m_UIHandler->Release();
        m_UIHandler = nullptr;
    }
    if (m_Site)
        m_Site->Release();
    m_Site = Site;
    if (!m_Site)
        return S_OK;
    m_Site->AddRef();
    if (SUCCEEDED(m_Site->QueryInterface(IID_IDocHostUIHandler, (void **)&m_UIHandler)) && m_UIHandler)
    {
        DOCHOSTUIINFO Info = { sizeof(Info) };
        m_UIHandler->GetHostInfo(&Info);
        if (Info.pchHostCss)
            CoTaskMemFree(Info.pchHostCss);
        if (Info.pchHostNS)
            CoTaskMemFree(Info.pchHostNS);
    }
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
    InPlaceDeactivate();
    return S_OK;
}

STDMETHODIMP
Document::GetMoniker(DWORD, DWORD, IMoniker **Moniker)
{
    *Moniker = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::GetClipboardData(DWORD, IDataObject **Data)
{
    *Data = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::DoVerb(LONG Verb, LPMSG, IOleClientSite *ActiveSite, LONG, HWND, LPCRECT Rect)
{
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
        hr = DocumentSite->ActivateMe(nullptr);
        DocumentSite->Release();
        return hr;
    }
    hr = Site->QueryInterface(IID_IOleInPlaceSite, (void **)&InPlaceSite);
    if (FAILED(hr) || !InPlaceSite)
        return E_NOINTERFACE;
    if (Rect)
        m_Rect = *Rect;
    hr = Activate(InPlaceSite, Rect, Verb != OLEIVERB_INPLACEACTIVATE);
    InPlaceSite->Release();
    return hr;
}

STDMETHODIMP
Document::EnumVerbs(IEnumOLEVERB **Verbs)
{
    *Verbs = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::GetUserClassID(CLSID *Clsid)
{
    return GetClassID(Clsid);
}

STDMETHODIMP
Document::GetUserType(DWORD, LPOLESTR *Type)
{
    *Type = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::Advise(IAdviseSink *, DWORD *Cookie)
{
    *Cookie = 0;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::EnumAdvise(IEnumSTATDATA **Advise)
{
    *Advise = nullptr;
    return E_NOTIMPL;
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
    if (m_ActiveSite && m_ActiveSite != Site)
        InPlaceDeactivate();
    if (!m_InPlaceActive)
    {
        OLEINPLACEFRAMEINFO Info = { sizeof(Info) };
        RECT Position, Clip;
        HWND Parent = nullptr;

        if (Site->CanInPlaceActivate() != S_OK)
            return E_FAIL;
        Site->OnInPlaceActivate();
        Site->GetWindow(&Parent);
        if (FAILED(Site->GetWindowContext(&m_Frame, &m_UIWindow, &Position, &Clip, &Info)))
        {
            m_Frame = nullptr;
            m_UIWindow = nullptr;
        }
        else if (!Rect)
        {
            m_Rect = Position;
        }
        if (Rect)
            m_Rect = *Rect;
        m_ActiveSite = Site;
        m_ActiveSite->AddRef();
        SetParent(m_View, Parent ? Parent : m_Parking);
        SetWindowPos(m_View, HWND_TOP, m_Rect.left, m_Rect.top, m_Rect.right - m_Rect.left, m_Rect.bottom - m_Rect.top,
                     SWP_SHOWWINDOW);
        m_InPlaceActive = true;
    }
    if (UI && !m_UIActive)
    {
        m_ActiveSite->OnUIActivate();
        if (m_Frame)
            m_Frame->SetActiveObject(static_cast<IOleInPlaceActiveObject *>(this), L"");
        if (m_UIWindow)
            m_UIWindow->SetActiveObject(static_cast<IOleInPlaceActiveObject *>(this), L"");
        if (m_UIHandler)
        {
            m_UIHandler->ShowUI(DOCHOSTUITYPE_BROWSE, static_cast<IOleInPlaceActiveObject *>(this), nullptr, m_Frame,
                                m_UIWindow);
        }
        m_UIActive = true;
    }
    return S_OK;
}

STDMETHODIMP
Document::UIDeactivate()
{
    if (!m_UIActive)
        return S_OK;
    m_UIActive = false;
    if (m_UIHandler)
        m_UIHandler->HideUI();
    if (m_Frame)
        m_Frame->SetActiveObject(nullptr, nullptr);
    if (m_UIWindow)
        m_UIWindow->SetActiveObject(nullptr, nullptr);
    if (m_ActiveSite)
        m_ActiveSite->OnUIDeactivate(FALSE);
    return S_OK;
}

STDMETHODIMP
Document::InPlaceDeactivate()
{
    UIDeactivate();
    if (!m_InPlaceActive)
        return S_OK;
    m_InPlaceActive = false;
    ShowWindow(m_View, SW_HIDE);
    SetParent(m_View, m_Parking);
    if (m_ActiveSite)
        m_ActiveSite->OnInPlaceDeactivate();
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
    if (State)
        return E_NOTIMPL;
    SetInPlaceSite(Site);
    *View = static_cast<IOleDocumentView *>(this);
    AddRef();
    return S_OK;
}

STDMETHODIMP
Document::GetDocMiscStatus(DWORD *Status)
{
    *Status = 0;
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
    if (m_InPlaceActive)
    {
        ShowWindow(m_View, SW_SHOW);
        return S_OK;
    }
    return Activate(m_ViewSite, &m_Rect, false);
}

STDMETHODIMP
Document::UIActivate(BOOL Activate)
{
    if (!Activate)
        return UIDeactivate();
    if (!m_ViewSite)
        return E_UNEXPECTED;
    return this->Activate(m_ViewSite, &m_Rect, true);
}

STDMETHODIMP
Document::CloseView(DWORD)
{
    return InPlaceDeactivate();
}

STDMETHODIMP
Document::Clone(IOleInPlaceSite *, IOleDocumentView **View)
{
    *View = nullptr;
    return E_NOTIMPL;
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
    *Target = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::GetClassID(CLSID *Clsid)
{
    if (!Clsid)
        return E_POINTER;
    *Clsid = CLSID_HTMLDocument;
    return S_OK;
}

void
Document::BeginLoad(const std::string &Data, const std::string &Url)
{
    m_Html = DecodeText(Data);
    m_Url = Url;
    m_Pending = true;
    SetState(READYSTATE_LOADING);
    PostMessageW(m_Parking, WM_LNTWEB_START, 0, 0);
}

void
Document::Start()
{
    if (!m_Pending)
        return;
    m_Pending = false;
    if (!LoadView(m_View, m_Html, m_Url, true))
    {
        SetState(READYSTATE_INTERACTIVE);
        SetState(READYSTATE_COMPLETE);
    }
}

STDMETHODIMP
Document::InitNew()
{
    BeginLoad(LNTWEB_BLANK, "about:blank");
    return S_OK;
}

STDMETHODIMP
Document::Load(LPSTREAM Stream)
{
    if (!Stream)
        return E_INVALIDARG;
    BeginLoad(ReadStream(Stream), "about:blank");
    return S_OK;
}

STDMETHODIMP
Document::Load(BOOL, IMoniker *Moniker, LPBC, DWORD)
{
    IBindCtx *Context = nullptr;
    LPOLESTR Name = nullptr;
    IStream *Stream = nullptr;
    HRESULT hr;

    if (!Moniker)
        return E_INVALIDARG;
    hr = CreateBindCtx(0, &Context);
    if (SUCCEEDED(hr))
        hr = Moniker->GetDisplayName(Context, nullptr, &Name);
    if (Context)
        Context->Release();
    if (FAILED(hr))
        return hr;
    std::string Url = WideToUtf8(Name);
    hr = URLOpenBlockingStreamW(nullptr, Name, &Stream, 0, nullptr);
    CoTaskMemFree(Name);
    if (FAILED(hr))
        return hr;
    BeginLoad(ReadStream(Stream), Url);
    Stream->Release();
    return S_OK;
}

STDMETHODIMP
Document::GetCurMoniker(IMoniker **Moniker)
{
    *Moniker = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::EnumConnectionPoints(IEnumConnectionPoints **Points)
{
    *Points = nullptr;
    return E_NOTIMPL;
}

STDMETHODIMP
Document::FindConnectionPoint(REFIID Iid, IConnectionPoint **Point)
{
    if (!Point)
        return E_POINTER;
    *Point = nullptr;
    if (!IsEqualIID(Iid, IID_IPropertyNotifySink))
        return CONNECT_E_NOCONNECTION;
    *Point = &m_Point;
    AddRef();
    return S_OK;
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
    return static_cast<IHTMLDocument2 *>(m_Owner)->AddRef();
}

STDMETHODIMP_(ULONG)
ConnectionPoint::Release()
{
    return static_cast<IHTMLDocument2 *>(m_Owner)->Release();
}

STDMETHODIMP
ConnectionPoint::GetConnectionInterface(IID *Iid)
{
    if (!Iid)
        return E_POINTER;
    *Iid = IID_IPropertyNotifySink;
    return S_OK;
}

STDMETHODIMP
ConnectionPoint::GetConnectionPointContainer(IConnectionPointContainer **Container)
{
    if (!Container)
        return E_POINTER;
    return static_cast<IHTMLDocument2 *>(m_Owner)->QueryInterface(IID_IConnectionPointContainer, (void **)Container);
}

STDMETHODIMP
ConnectionPoint::Advise(IUnknown *Sink, DWORD *Cookie)
{
    return m_Owner->AdviseSink(Sink, Cookie);
}

STDMETHODIMP
ConnectionPoint::Unadvise(DWORD Cookie)
{
    return m_Owner->UnadviseSink(Cookie);
}

STDMETHODIMP
ConnectionPoint::EnumConnections(IEnumConnections **Connections)
{
    if (!Connections)
        return E_POINTER;
    *Connections = nullptr;
    return E_NOTIMPL;
}

HRESULT
Document::AdviseSink(IUnknown *Sink, DWORD *Cookie)
{
    IPropertyNotifySink *Notify = nullptr;

    if (!Sink || !Cookie)
        return E_POINTER;
    if (FAILED(Sink->QueryInterface(IID_IPropertyNotifySink, (void **)&Notify)) || !Notify)
        return CONNECT_E_CANNOTCONNECT;
    *Cookie = m_NextCookie++;
    m_Sinks.emplace_back(*Cookie, Notify);
    return S_OK;
}

HRESULT
Document::UnadviseSink(DWORD Cookie)
{
    for (auto Entry = m_Sinks.begin(); Entry != m_Sinks.end(); ++Entry)
    {
        if (Entry->first == Cookie)
        {
            IPropertyNotifySink *Sink = Entry->second;
            m_Sinks.erase(Entry);
            Sink->Release();
            return S_OK;
        }
    }
    return CONNECT_E_NOCONNECTION;
}

void
Document::SetState(READYSTATE State)
{
    std::vector<IPropertyNotifySink *> Sinks;

    if (State == m_State)
        return;
    m_State = State;
    AddRef();
    for (auto &Entry : m_Sinks)
    {
        Entry.second->AddRef();
        Sinks.push_back(Entry.second);
    }
    for (IPropertyNotifySink *Sink : Sinks)
    {
        Sink->OnChanged(DISPID_READYSTATE);
        Sink->Release();
    }
    Release();
}

void
Document::StateChanged(const std::string &State)
{
    if (State == "interactive" && m_State < READYSTATE_INTERACTIVE)
        SetState(READYSTATE_INTERACTIVE);
    else if (State == "complete")
        SetState(READYSTATE_COMPLETE);
}

IDispatch *
Document::External()
{
    IDispatch *Found = nullptr;

    if (!m_UIHandler || FAILED(m_UIHandler->GetExternal(&Found)))
        return nullptr;
    return Found;
}

void
Document::External(ExternalCall &Call)
{
    std::wstring Name = Utf8ToWide(Call.Name);
    LPOLESTR Names[1] = { &Name[0] };
    std::vector<VARIANT> Arguments(Call.Arguments.size());
    DISPPARAMS Params = { nullptr, nullptr, (UINT)Arguments.size(), 0 };
    IDispatch *Target;
    VARIANT Result;
    EXCEPINFO Exception = {};
    UINT ArgumentError = 0;
    DISPID Id = DISPID_UNKNOWN;
    HRESULT hr;

    AddRef();
    Target = External();
    if (!Target)
    {
        Release();
        return;
    }
    hr = Target->GetIDsOfNames(IID_NULL, Names, 1, LOCALE_USER_DEFAULT, &Id);
    if (FAILED(hr))
    {
        Call.Result.Text = "Object doesn't support property or method '" + Call.Name + "'";
        Target->Release();
        Release();
        return;
    }
    for (size_t Index = 0; Index < Arguments.size(); Index++)
    {
        VariantInit(&Arguments[Arguments.size() - 1 - Index]);
        ToVariant(Call.Arguments[Index], &Arguments[Arguments.size() - 1 - Index]);
    }
    Params.rgvarg = Arguments.empty() ? nullptr : Arguments.data();
    VariantInit(&Result);
    hr = Target->Invoke(Id, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &Params, &Result, &Exception,
                        &ArgumentError);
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
        Call.Result.Text = Exception.bstrDescription ? WideToUtf8(Exception.bstrDescription) : Text;
    }
    SysFreeString(Exception.bstrSource);
    SysFreeString(Exception.bstrDescription);
    SysFreeString(Exception.bstrHelpFile);
    VariantClear(&Result);
    Target->Release();
    Release();
}

bool
Document::Evaluate(const std::string &Code, ScriptValue &Result)
{
    bool Done;

    AddRef();
    Start();
    Done = EvaluateScript(ViewScript(m_View), Code, Result);
    Release();
    return Done;
}

HRESULT
Document::DynamicIds(const std::string &Target, LPOLESTR *Names, UINT Count, DISPID *Ids)
{
    ScriptValue Found;
    std::string Name;
    size_t Index;

    if (!Names || !Ids)
        return E_POINTER;
    for (UINT Item = 0; Item < Count; Item++)
        Ids[Item] = DISPID_UNKNOWN;
    if (!Count)
        return S_OK;
    Name = WideToUtf8(Names[0]);
    if (!Evaluate("(" + Quote(Name) + " in Object(" + Target + "))", Found) ||
        Found.Type != ScriptValue::Kind::Boolean || !Found.Boolean)
    {
        return DISP_E_UNKNOWNNAME;
    }
    for (Index = 0; Index < m_Names.size() && m_Names[Index] != Name; Index++)
        ;
    if (Index == m_Names.size())
        m_Names.push_back(Name);
    Ids[0] = LNTWEB_DISPID_BASE + (DISPID)Index;
    return Count > 1 ? DISP_E_UNKNOWNNAME : S_OK;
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
    if (Flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF))
    {
        if (!Count)
            return DISP_E_PARAMNOTOPTIONAL;
        Code = Member + " = " + Literal(Params->rgvarg[0]);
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
        case VT_DISPATCH:
        case VT_UNKNOWN:
            if (V_UNKNOWN(Source) &&
                SUCCEEDED(V_UNKNOWN(Source)->QueryInterface(IID_LntWebObject, (void **)&Object)))
            {
                Text = "__lntDeref(" + NumberLiteral(static_cast<Element *>(static_cast<IHTMLElement *>(
                                                         (void *)Object))->Handle()) + ")";
                Object->Release();
                return Text;
            }
            return "undefined";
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
            /* TODO: Expose host objects returned through window.external to the page */
            break;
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
        {
            Element *Found = new (std::nothrow) Element(this, Value.Number);
            if (!Found)
                return E_OUTOFMEMORY;
            V_VT(Result) = VT_DISPATCH;
            V_DISPATCH(Result) = static_cast<IHTMLElement *>(Found);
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
    *Result = new (std::nothrow) Element(this, Value.Number);
    return *Result ? S_OK : E_OUTOFMEMORY;
}

}

using namespace lntweb;

extern "C" HRESULT WINAPI
LntWebCreateDocument(REFIID Iid, void **Object)
{
    Document *Created;
    HRESULT hr;

    if (!Object)
        return E_POINTER;
    *Object = nullptr;
    Created = new (std::nothrow) Document;
    if (!Created)
        return E_OUTOFMEMORY;
    if (!Created->Initialize())
    {
        Created->Release();
        return E_FAIL;
    }
    hr = Created->QueryInterface(Iid, Object);
    Created->Release();
    return hr;
}
