/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Tests for embedding the HTML document and the WebBrowser control in an OLE host
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>
#include <ole2.h>
#include <exdisp.h>
#include <exdispid.h>
#include <mshtml.h>
#include <mshtmhst.h>
#include <mshtmdid.h>
#include <servprov.h>
#include <stdio.h>

static const char g_Page[] =
    "<html><head><title>probe page</title>\r\n"
    "<script type=\"text/javascript\">\r\n"
    "function pageFunc(a) { return a * 2; }\r\n"
    "function onLoaded() { document.getElementById('x').innerHTML = 'ext=' + window.external.Ping('onload'); }\r\n"
    "</script></head>\r\n"
    "<body onload=\"onLoaded()\"><div id=\"x\">static</div><p>hello</p></body></html>\r\n";

struct HOST_STATE
{
    HWND Window;
    LONG HostInfoCalls;
    LONG ExternalRequests;
    LONG InPlaceActivations;
    LONG UIActivations;
    LONG ShowUICalls;
    LONG ExternalCalls;
    WCHAR ExternalArgs[2][16];
    LONG Order;
    LONG BeforeNavigate;
    LONG NavigateComplete;
    LONG DocumentComplete;
    LONG NavigateError;
    LONG ReadyLoading;
    LONG ReadyInteractive;
    LONG ReadyComplete;
    BOOL OnloadCalled;
    IHTMLDocument2 *Document;
};

static HOST_STATE g_State;

static LONG
NextOrder(VOID)
{
    return ++g_State.Order;
}

class CExternal : public IDispatch
{
public:
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv)
    {
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IDispatch))
        {
            *ppv = static_cast<IDispatch *>(this);
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }
    STDMETHODIMP_(ULONG) Release() { return 1; }
    STDMETHODIMP GetTypeInfoCount(UINT *Count) { *Count = 0; return S_OK; }
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) { *Info = NULL; return E_NOTIMPL; }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids)
    {
        ok(Count == 1, "GetIDsOfNames: Count = %u\n", Count);
        if (Count == 1 && !_wcsicmp(Names[0], L"Ping"))
        {
            Ids[0] = 1;
            return S_OK;
        }
        Ids[0] = DISPID_UNKNOWN;
        return DISP_E_UNKNOWNNAME;
    }
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *, UINT *)
    {
        if (Id != 1)
            return DISP_E_MEMBERNOTFOUND;
        ok(Params && Params->cArgs == 1, "Ping: cArgs = %u\n", Params ? Params->cArgs : 0);
        if (Params && Params->cArgs == 1 && V_VT(&Params->rgvarg[0]) == VT_BSTR)
        {
            if (g_State.ExternalCalls < 2)
                wcsncpy(g_State.ExternalArgs[g_State.ExternalCalls], V_BSTR(&Params->rgvarg[0]), 15);
            if (!wcscmp(V_BSTR(&Params->rgvarg[0]), L"onload"))
                g_State.OnloadCalled = TRUE;
        }
        g_State.ExternalCalls++;
        if (Result)
        {
            V_VT(Result) = VT_I4;
            V_I4(Result) = 42;
        }
        return S_OK;
    }
};

static CExternal g_External;

class CSite : public IOleClientSite, public IOleInPlaceSite, public IOleInPlaceFrame, public IDocHostUIHandler
{
public:
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv)
    {
        *ppv = NULL;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IOleClientSite))
            *ppv = static_cast<IOleClientSite *>(this);
        else if (IsEqualIID(riid, IID_IOleInPlaceSite) || IsEqualIID(riid, IID_IOleWindow))
            *ppv = static_cast<IOleInPlaceSite *>(this);
        else if (IsEqualIID(riid, IID_IOleInPlaceFrame) || IsEqualIID(riid, IID_IOleInPlaceUIWindow))
            *ppv = static_cast<IOleInPlaceFrame *>(this);
        else if (IsEqualIID(riid, IID_IDocHostUIHandler))
            *ppv = static_cast<IDocHostUIHandler *>(this);
        return *ppv ? S_OK : E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }
    STDMETHODIMP_(ULONG) Release() { return 1; }

    STDMETHODIMP SaveObject() { return E_NOTIMPL; }
    STDMETHODIMP GetMoniker(DWORD, DWORD, IMoniker **Moniker) { *Moniker = NULL; return E_NOTIMPL; }
    STDMETHODIMP GetContainer(IOleContainer **Container) { *Container = NULL; return E_NOINTERFACE; }
    STDMETHODIMP ShowObject() { return S_OK; }
    STDMETHODIMP OnShowWindow(BOOL) { return S_OK; }
    STDMETHODIMP RequestNewObjectLayout() { return E_NOTIMPL; }

    STDMETHODIMP GetWindow(HWND *Window) { *Window = g_State.Window; return S_OK; }
    STDMETHODIMP ContextSensitiveHelp(BOOL) { return E_NOTIMPL; }

    STDMETHODIMP CanInPlaceActivate() { return S_OK; }
    STDMETHODIMP OnInPlaceActivate() { g_State.InPlaceActivations++; return S_OK; }
    STDMETHODIMP OnUIActivate() { g_State.UIActivations++; return S_OK; }
    STDMETHODIMP GetWindowContext(IOleInPlaceFrame **Frame, IOleInPlaceUIWindow **Doc, LPRECT Pos, LPRECT Clip, LPOLEINPLACEFRAMEINFO Info)
    {
        *Frame = static_cast<IOleInPlaceFrame *>(this);
        *Doc = NULL;
        GetClientRect(g_State.Window, Pos);
        *Clip = *Pos;
        Info->fMDIApp = FALSE;
        Info->hwndFrame = g_State.Window;
        Info->haccel = NULL;
        Info->cAccelEntries = 0;
        return S_OK;
    }
    STDMETHODIMP Scroll(SIZE) { return E_NOTIMPL; }
    STDMETHODIMP OnUIDeactivate(BOOL) { return S_OK; }
    STDMETHODIMP OnInPlaceDeactivate() { return S_OK; }
    STDMETHODIMP DiscardUndoState() { return E_NOTIMPL; }
    STDMETHODIMP DeactivateAndUndo() { return E_NOTIMPL; }
    STDMETHODIMP OnPosRectChange(LPCRECT) { return S_OK; }

    STDMETHODIMP GetBorder(LPRECT) { return INPLACE_E_NOTOOLSPACE; }
    STDMETHODIMP RequestBorderSpace(LPCBORDERWIDTHS) { return INPLACE_E_NOTOOLSPACE; }
    STDMETHODIMP SetBorderSpace(LPCBORDERWIDTHS) { return S_OK; }
    STDMETHODIMP SetActiveObject(IOleInPlaceActiveObject *, LPCOLESTR) { return S_OK; }
    STDMETHODIMP InsertMenus(HMENU, LPOLEMENUGROUPWIDTHS) { return E_NOTIMPL; }
    STDMETHODIMP SetMenu(HMENU, HOLEMENU, HWND) { return S_OK; }
    STDMETHODIMP RemoveMenus(HMENU) { return E_NOTIMPL; }
    STDMETHODIMP SetStatusText(LPCOLESTR) { return S_OK; }
    STDMETHODIMP EnableModeless(BOOL) { return S_OK; }
    STDMETHODIMP TranslateAccelerator(LPMSG, WORD) { return S_FALSE; }

    STDMETHODIMP ShowContextMenu(DWORD, POINT *, IUnknown *, IDispatch *) { return S_OK; }
    STDMETHODIMP GetHostInfo(DOCHOSTUIINFO *Info)
    {
        g_State.HostInfoCalls++;
        Info->dwFlags = DOCHOSTUIFLAG_NO3DBORDER | DOCHOSTUIFLAG_SCROLL_NO;
        Info->dwDoubleClick = DOCHOSTUIDBLCLK_DEFAULT;
        return S_OK;
    }
    STDMETHODIMP ShowUI(DWORD, IOleInPlaceActiveObject *, IOleCommandTarget *, IOleInPlaceFrame *, IOleInPlaceUIWindow *)
    {
        g_State.ShowUICalls++;
        return S_OK;
    }
    STDMETHODIMP HideUI() { return S_OK; }
    STDMETHODIMP UpdateUI() { return S_OK; }
    STDMETHODIMP OnDocWindowActivate(BOOL) { return S_OK; }
    STDMETHODIMP OnFrameWindowActivate(BOOL) { return S_OK; }
    STDMETHODIMP ResizeBorder(LPCRECT, IOleInPlaceUIWindow *, BOOL) { return S_OK; }
    STDMETHODIMP TranslateAccelerator(LPMSG, const GUID *, DWORD) { return S_FALSE; }
    STDMETHODIMP GetOptionKeyPath(LPOLESTR *Path, DWORD) { *Path = NULL; return S_FALSE; }
    STDMETHODIMP GetDropTarget(IDropTarget *, IDropTarget **Target) { *Target = NULL; return E_NOTIMPL; }
    STDMETHODIMP GetExternal(IDispatch **Dispatch)
    {
        g_State.ExternalRequests++;
        *Dispatch = &g_External;
        return S_OK;
    }
    STDMETHODIMP TranslateUrl(DWORD, LPWSTR, LPWSTR *Out) { *Out = NULL; return S_FALSE; }
    STDMETHODIMP FilterDataObject(IDataObject *, IDataObject **Out) { *Out = NULL; return S_FALSE; }
};

static CSite g_Site;

class CSink : public IDispatch, public IPropertyNotifySink
{
public:
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv)
    {
        *ppv = NULL;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IDispatch) || IsEqualIID(riid, DIID_DWebBrowserEvents2))
            *ppv = static_cast<IDispatch *>(this);
        else if (IsEqualIID(riid, IID_IPropertyNotifySink))
            *ppv = static_cast<IPropertyNotifySink *>(this);
        return *ppv ? S_OK : E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }
    STDMETHODIMP_(ULONG) Release() { return 1; }
    STDMETHODIMP GetTypeInfoCount(UINT *Count) { *Count = 0; return S_OK; }
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo **Info) { *Info = NULL; return E_NOTIMPL; }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *, UINT, LCID, DISPID *) { return E_NOTIMPL; }
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD, DISPPARAMS *, VARIANT *, EXCEPINFO *, UINT *)
    {
        switch (Id)
        {
            case DISPID_BEFORENAVIGATE2:
                if (!g_State.BeforeNavigate)
                    g_State.BeforeNavigate = NextOrder();
                break;
            case DISPID_NAVIGATECOMPLETE2:
                if (!g_State.NavigateComplete)
                    g_State.NavigateComplete = NextOrder();
                break;
            case DISPID_DOCUMENTCOMPLETE:
                if (!g_State.DocumentComplete)
                    g_State.DocumentComplete = NextOrder();
                break;
            case DISPID_NAVIGATEERROR:
                g_State.NavigateError = NextOrder();
                break;
        }
        return S_OK;
    }
    STDMETHODIMP OnChanged(DISPID Id)
    {
        BSTR State = NULL;

        if (Id != DISPID_READYSTATE || !g_State.Document)
            return S_OK;
        if (FAILED(g_State.Document->get_readyState(&State)) || !State)
            return S_OK;
        if (!wcscmp(State, L"loading") && !g_State.ReadyLoading)
            g_State.ReadyLoading = NextOrder();
        else if (!wcscmp(State, L"interactive") && !g_State.ReadyInteractive)
            g_State.ReadyInteractive = NextOrder();
        else if (!wcscmp(State, L"complete") && !g_State.ReadyComplete)
            g_State.ReadyComplete = NextOrder();
        SysFreeString(State);
        return S_OK;
    }
    STDMETHODIMP OnRequestEdit(DISPID) { return S_OK; }
};

static CSink g_Sink;

static BOOL
WebBrowserDone(VOID)
{
    return g_State.NavigateError || (g_State.DocumentComplete && g_State.OnloadCalled);
}

static BOOL
DocumentDone(VOID)
{
    return g_State.ReadyComplete && g_State.OnloadCalled;
}

static VOID
PumpUntil(BOOL (*Done)(VOID))
{
    MSG Msg;

    while (!Done() && GetMessageW(&Msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&Msg);
        DispatchMessageW(&Msg);
    }
}

static HRESULT
Advise(IUnknown *Object, REFIID Iid, IUnknown *Sink)
{
    IConnectionPointContainer *Container = NULL;
    IConnectionPoint *Point = NULL;
    DWORD Cookie = 0;
    HRESULT hr;

    hr = Object->QueryInterface(IID_IConnectionPointContainer, (void **)&Container);
    if (SUCCEEDED(hr))
        hr = Container->FindConnectionPoint(Iid, &Point);
    if (SUCCEEDED(hr))
        hr = Point->Advise(Sink, &Cookie);
    if (Point)
        Point->Release();
    if (Container)
        Container->Release();
    return hr;
}

static VOID
CheckBstr(BSTR Value, PCWSTR Expected, PCSTR What)
{
    ok(Value && !wcscmp(Value, Expected), "%s = %s, expected %s\n", What, wine_dbgstr_w(Value), wine_dbgstr_w(Expected));
}

static VOID
CheckMarkup(IHTMLElement *Element, BOOL Outer, PCWSTR Expected, PCSTR What)
{
    WCHAR Normalized[256];
    BSTR Value = NULL;
    SIZE_T Length = 0;
    HRESULT hr;

    hr = Outer ? Element->get_outerHTML(&Value) : Element->get_innerHTML(&Value);
    ok(hr == S_OK && Value, "%s: hr = 0x%08lx\n", What, hr);
    if (!Value)
        return;
    for (PCWSTR p = Value; *p && Length < _countof(Normalized) - 1; p++)
    {
        if (*p != L'"' && *p != L'\r' && *p != L'\n')
            Normalized[Length++] = towlower(*p);
    }
    Normalized[Length] = UNICODE_NULL;
    ok(!wcscmp(Normalized, Expected), "%s = %s, expected %s\n", What, wine_dbgstr_w(Value), wine_dbgstr_w(Expected));
    SysFreeString(Value);
}

static VOID
CheckDocument(IHTMLDocument2 *Document)
{
    BSTR Value = NULL;
    HRESULT hr;

    hr = Document->get_title(&Value);
    ok(hr == S_OK, "get_title: hr = 0x%08lx\n", hr);
    CheckBstr(Value, L"probe page", "title");
    SysFreeString(Value);
    Value = NULL;

    hr = Document->get_readyState(&Value);
    ok(hr == S_OK, "get_readyState: hr = 0x%08lx\n", hr);
    CheckBstr(Value, L"complete", "readyState");
    SysFreeString(Value);
    Value = NULL;

    IHTMLElement *Body = NULL;
    hr = Document->get_body(&Body);
    ok(hr == S_OK && Body, "get_body: hr = 0x%08lx, Body = %p\n", hr, Body);
    if (Body)
    {
        CheckMarkup(Body, FALSE, L"<div id=x>ext=42</div><p>hello</p>", "body.innerHTML");
        Body->Release();
    }

    IHTMLDocument3 *Document3 = NULL;
    hr = Document->QueryInterface(IID_IHTMLDocument3, (void **)&Document3);
    ok(hr == S_OK, "QueryInterface(IHTMLDocument3): hr = 0x%08lx\n", hr);
    if (Document3)
    {
        IHTMLElement *Element = NULL;
        BSTR Id = SysAllocString(L"x");
        hr = Document3->getElementById(Id, &Element);
        SysFreeString(Id);
        ok(hr == S_OK && Element, "getElementById: hr = 0x%08lx, Element = %p\n", hr, Element);
        if (Element)
        {
            hr = Element->get_innerHTML(&Value);
            ok(hr == S_OK, "get_innerHTML: hr = 0x%08lx\n", hr);
            CheckBstr(Value, L"ext=42", "x.innerHTML after onload");
            SysFreeString(Value);
            Value = NULL;
            CheckMarkup(Element, TRUE, L"<div id=x>ext=42</div>", "x.outerHTML");
            Element->Release();
        }
        Document3->Release();
    }

    IDispatch *Script = NULL;
    hr = Document->get_Script(&Script);
    ok(hr == S_OK && Script, "get_Script: hr = 0x%08lx, Script = %p\n", hr, Script);
    if (Script)
    {
        LPOLESTR Name = (LPOLESTR)L"pageFunc";
        DISPID Id = DISPID_UNKNOWN;
        hr = Script->GetIDsOfNames(IID_NULL, &Name, 1, LOCALE_USER_DEFAULT, &Id);
        ok(hr == S_OK, "GetIDsOfNames(pageFunc): hr = 0x%08lx\n", hr);
        if (hr == S_OK)
        {
            VARIANT Arg, Result;
            DISPPARAMS Params = { &Arg, NULL, 1, 0 };
            V_VT(&Arg) = VT_I4;
            V_I4(&Arg) = 21;
            VariantInit(&Result);
            hr = Script->Invoke(Id, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &Params, &Result, NULL, NULL);
            ok(hr == S_OK, "Invoke(pageFunc): hr = 0x%08lx\n", hr);
            ok(V_VT(&Result) == VT_I4 && V_I4(&Result) == 42, "pageFunc(21): vt %d, value %ld\n",
               V_VT(&Result), V_VT(&Result) == VT_I4 ? V_I4(&Result) : -1);
            VariantClear(&Result);
        }
        Script->Release();
    }

    IHTMLWindow2 *Window = NULL;
    hr = Document->get_parentWindow(&Window);
    ok(hr == S_OK && Window, "get_parentWindow: hr = 0x%08lx, Window = %p\n", hr, Window);
    if (Window)
    {
        VARIANT Result;
        BSTR Code = SysAllocString(L"document.title = 'exec ' + window.external.Ping('exec');");
        BSTR Language = SysAllocString(L"JScript");
        VariantInit(&Result);
        hr = Window->execScript(Code, Language, &Result);
        ok(hr == S_OK, "execScript: hr = 0x%08lx\n", hr);
        VariantClear(&Result);
        SysFreeString(Code);
        SysFreeString(Language);
        Window->Release();
    }

    hr = Document->get_title(&Value);
    ok(hr == S_OK, "get_title after execScript: hr = 0x%08lx\n", hr);
    CheckBstr(Value, L"exec 42", "title after execScript");
    SysFreeString(Value);

    ok(g_State.ExternalCalls == 2, "external calls = %ld\n", g_State.ExternalCalls);
    ok(!wcscmp(g_State.ExternalArgs[0], L"onload"), "first external call = %s\n", wine_dbgstr_w(g_State.ExternalArgs[0]));
    ok(!wcscmp(g_State.ExternalArgs[1], L"exec"), "second external call = %s\n", wine_dbgstr_w(g_State.ExternalArgs[1]));
    ok(g_State.ExternalRequests >= 2, "GetExternal calls = %ld\n", g_State.ExternalRequests);
    ok(g_State.HostInfoCalls >= 1, "GetHostInfo calls = %ld\n", g_State.HostInfoCalls);
}

static LRESULT CALLBACK
HostWndProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static BOOL
CreateHost(VOID)
{
    WNDCLASSW Class = { 0 };

    ZeroMemory(&g_State, sizeof(g_State));
    Class.lpfnWndProc = HostWndProc;
    Class.hInstance = GetModuleHandleW(NULL);
    Class.lpszClassName = L"MshtmlEmbedHost";
    RegisterClassW(&Class);
    g_State.Window = CreateWindowExW(0, Class.lpszClassName, L"mshtml_apitest", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                     0, 0, 640, 480, NULL, NULL, Class.hInstance, NULL);
    ok(g_State.Window != NULL, "CreateWindowExW failed: %lu\n", GetLastError());
    return g_State.Window != NULL;
}

static VOID
DestroyHost(VOID)
{
    DestroyWindow(g_State.Window);
    UnregisterClassW(L"MshtmlEmbedHost", GetModuleHandleW(NULL));
}

START_TEST(WebBrowserEmbed)
{
    WCHAR Path[MAX_PATH], Url[MAX_PATH + 16];
    IOleObject *OleObject = NULL;
    IWebBrowser2 *Browser = NULL;
    IDispatch *DocumentDispatch = NULL;
    READYSTATE ReadyState = READYSTATE_UNINITIALIZED;
    HANDLE File;
    DWORD Written;
    RECT Rect;
    HRESULT hr;

    hr = OleInitialize(NULL);
    ok(hr == S_OK, "OleInitialize: hr = 0x%08lx\n", hr);
    if (!CreateHost())
        goto Uninit;

    GetTempPathW(MAX_PATH, Path);
    wcscat(Path, L"mshtml_apitest.html");
    File = CreateFileW(Path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    ok(File != INVALID_HANDLE_VALUE, "CreateFileW failed: %lu\n", GetLastError());
    if (File == INVALID_HANDLE_VALUE)
        goto Destroy;
    WriteFile(File, g_Page, sizeof(g_Page) - 1, &Written, NULL);
    CloseHandle(File);
    _snwprintf(Url, _countof(Url), L"file:///%s", Path);
    for (PWSTR p = Url; *p; p++)
        if (*p == L'\\')
            *p = L'/';

    hr = CoCreateInstance(CLSID_WebBrowser, NULL, CLSCTX_INPROC_SERVER, IID_IOleObject, (void **)&OleObject);
    ok(hr == S_OK, "CoCreateInstance(CLSID_WebBrowser): hr = 0x%08lx\n", hr);
    if (FAILED(hr))
        goto Delete;

    hr = OleObject->SetClientSite(&g_Site);
    ok(hr == S_OK, "SetClientSite: hr = 0x%08lx\n", hr);
    GetClientRect(g_State.Window, &Rect);
    hr = OleObject->DoVerb(OLEIVERB_INPLACEACTIVATE, NULL, &g_Site, 0, g_State.Window, &Rect);
    ok(hr == S_OK, "DoVerb(OLEIVERB_INPLACEACTIVATE): hr = 0x%08lx\n", hr);
    ok(g_State.InPlaceActivations == 1, "OnInPlaceActivate calls = %ld\n", g_State.InPlaceActivations);

    hr = OleObject->QueryInterface(IID_IWebBrowser2, (void **)&Browser);
    ok(hr == S_OK, "QueryInterface(IWebBrowser2): hr = 0x%08lx\n", hr);
    if (FAILED(hr))
        goto Close;
    hr = Advise(Browser, DIID_DWebBrowserEvents2, static_cast<IDispatch *>(&g_Sink));
    ok(hr == S_OK, "Advise(DWebBrowserEvents2): hr = 0x%08lx\n", hr);

    {
        VARIANT Target, Empty;
        V_VT(&Target) = VT_BSTR;
        V_BSTR(&Target) = SysAllocString(Url);
        VariantInit(&Empty);
        hr = Browser->Navigate2(&Target, &Empty, &Empty, &Empty, &Empty);
        ok(hr == S_OK, "Navigate2: hr = 0x%08lx\n", hr);
        VariantClear(&Target);
    }
    PumpUntil(WebBrowserDone);

    ok(!g_State.NavigateError, "NavigateError fired\n");
    ok(g_State.BeforeNavigate != 0, "BeforeNavigate2 not fired\n");
    ok(g_State.NavigateComplete > g_State.BeforeNavigate, "NavigateComplete2 order %ld, BeforeNavigate2 %ld\n",
       g_State.NavigateComplete, g_State.BeforeNavigate);
    ok(g_State.DocumentComplete > g_State.NavigateComplete, "DocumentComplete order %ld, NavigateComplete2 %ld\n",
       g_State.DocumentComplete, g_State.NavigateComplete);
    if (!g_State.DocumentComplete)
        goto Close;

    hr = Browser->get_ReadyState(&ReadyState);
    ok(hr == S_OK && ReadyState == READYSTATE_COMPLETE, "get_ReadyState: hr = 0x%08lx, state %d\n", hr, ReadyState);
    hr = Browser->get_Document(&DocumentDispatch);
    ok(hr == S_OK && DocumentDispatch, "get_Document: hr = 0x%08lx, %p\n", hr, DocumentDispatch);
    if (DocumentDispatch)
    {
        IHTMLDocument2 *Document = NULL;
        hr = DocumentDispatch->QueryInterface(IID_IHTMLDocument2, (void **)&Document);
        ok(hr == S_OK, "QueryInterface(IHTMLDocument2): hr = 0x%08lx\n", hr);
        if (Document)
        {
            CheckDocument(Document);
            Document->Release();
        }
        DocumentDispatch->Release();
    }

Close:
    hr = OleObject->Close(OLECLOSE_NOSAVE);
    ok(hr == S_OK, "Close: hr = 0x%08lx\n", hr);
    OleObject->SetClientSite(NULL);
    if (Browser)
        Browser->Release();
    OleObject->Release();
Delete:
    DeleteFileW(Path);
Destroy:
    DestroyHost();
Uninit:
    OleUninitialize();
}

START_TEST(HTMLDocumentEmbed)
{
    IUnknown *Unknown = NULL;
    IOleObject *OleObject = NULL;
    IPersistStreamInit *Persist = NULL;
    IStream *Stream = NULL;
    HGLOBAL Memory;
    RECT Rect;
    HRESULT hr;

    hr = OleInitialize(NULL);
    ok(hr == S_OK, "OleInitialize: hr = 0x%08lx\n", hr);
    if (!CreateHost())
        goto Uninit;

    hr = CoCreateInstance(CLSID_HTMLDocument, NULL, CLSCTX_INPROC_SERVER, IID_IUnknown, (void **)&Unknown);
    ok(hr == S_OK, "CoCreateInstance(CLSID_HTMLDocument): hr = 0x%08lx\n", hr);
    if (FAILED(hr))
        goto Destroy;

    hr = Unknown->QueryInterface(IID_IOleObject, (void **)&OleObject);
    ok(hr == S_OK, "QueryInterface(IOleObject): hr = 0x%08lx\n", hr);
    hr = Unknown->QueryInterface(IID_IHTMLDocument2, (void **)&g_State.Document);
    ok(hr == S_OK, "QueryInterface(IHTMLDocument2): hr = 0x%08lx\n", hr);
    hr = Unknown->QueryInterface(IID_IPersistStreamInit, (void **)&Persist);
    ok(hr == S_OK, "QueryInterface(IPersistStreamInit): hr = 0x%08lx\n", hr);
    if (!OleObject || !g_State.Document || !Persist)
        goto Release;

    hr = OleObject->SetClientSite(&g_Site);
    ok(hr == S_OK, "SetClientSite: hr = 0x%08lx\n", hr);
    ok(g_State.HostInfoCalls >= 1, "GetHostInfo not called by SetClientSite\n");
    hr = Advise(Unknown, IID_IPropertyNotifySink, static_cast<IPropertyNotifySink *>(&g_Sink));
    ok(hr == S_OK, "Advise(IPropertyNotifySink): hr = 0x%08lx\n", hr);

    hr = Persist->InitNew();
    ok(hr == S_OK, "InitNew: hr = 0x%08lx\n", hr);
    Memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(g_Page) - 1);
    memcpy(GlobalLock(Memory), g_Page, sizeof(g_Page) - 1);
    GlobalUnlock(Memory);
    hr = CreateStreamOnHGlobal(Memory, TRUE, &Stream);
    ok(hr == S_OK, "CreateStreamOnHGlobal: hr = 0x%08lx\n", hr);
    hr = Persist->Load(Stream);
    ok(hr == S_OK, "Load: hr = 0x%08lx\n", hr);
    Stream->Release();

    GetClientRect(g_State.Window, &Rect);
    hr = OleObject->DoVerb(OLEIVERB_SHOW, NULL, &g_Site, 0, g_State.Window, &Rect);
    ok(hr == S_OK, "DoVerb(OLEIVERB_SHOW): hr = 0x%08lx\n", hr);
    ok(g_State.InPlaceActivations == 1, "OnInPlaceActivate calls = %ld\n", g_State.InPlaceActivations);
    ok(g_State.UIActivations == 1, "OnUIActivate calls = %ld\n", g_State.UIActivations);
    ok(g_State.ShowUICalls == 1, "ShowUI calls = %ld\n", g_State.ShowUICalls);

    PumpUntil(DocumentDone);

    ok(g_State.ReadyLoading != 0, "readyState \"loading\" not notified\n");
    ok(g_State.ReadyInteractive > g_State.ReadyLoading, "\"interactive\" order %ld, \"loading\" %ld\n",
       g_State.ReadyInteractive, g_State.ReadyLoading);
    ok(g_State.ReadyComplete > g_State.ReadyInteractive, "\"complete\" order %ld, \"interactive\" %ld\n",
       g_State.ReadyComplete, g_State.ReadyInteractive);
    CheckDocument(g_State.Document);

    hr = OleObject->Close(OLECLOSE_NOSAVE);
    ok(hr == S_OK, "Close: hr = 0x%08lx\n", hr);
    OleObject->SetClientSite(NULL);
Release:
    if (Persist)
        Persist->Release();
    if (g_State.Document)
        g_State.Document->Release();
    g_State.Document = NULL;
    if (OleObject)
        OleObject->Release();
    Unknown->Release();
Destroy:
    DestroyHost();
Uninit:
    OleUninitialize();
}
