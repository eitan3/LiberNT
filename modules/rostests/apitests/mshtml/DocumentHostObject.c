/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A host IDispatch seen from an IE9-mode page has no prototype and owns its members
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#define COBJMACROS
#define CONST_VTABLE
#include <apitest.h>
#include <objbase.h>
#include <oleauto.h>
#include <mshtml.h>
#include <mshtmhst.h>

static const CHAR HostObjectPage[] =
    "<!DOCTYPE html><html><head><meta http-equiv=\"X-UA-Compatible\" content=\"IE=9\">"
    "<script>"
    "function shape() {"
    " var x = window.external, r = [];"
    " try { r.push(Object.getPrototypeOf(x) === null ? 1 : 0); } catch (e) { r.push(\"e\"); }"
    " try { r.push(Object.prototype.hasOwnProperty.call(x, \"report\") ? 1 : 0); } catch (e) { r.push(\"e\"); }"
    " try { r.push(Object.prototype.hasOwnProperty.call(x, \"missing\") ? 1 : 0); } catch (e) { r.push(\"e\"); }"
    " try { r.push(\"report\" in x ? 1 : 0); } catch (e) { r.push(\"e\"); }"
    " try { r.push(\"missing\" in x ? 1 : 0); } catch (e) { r.push(\"e\"); }"
    " return r.join(\",\");"
    "}"
    "</script></head>"
    "<body onload=\"external.report(document.documentMode, shape())\">x</body></html>";

typedef struct
{
    IDispatch IDispatch;
    LONG Ref;
    LONG Calls;
    VARIANT Mode;
    VARIANT Result;
} HOST_EXTERNAL;

typedef struct
{
    IOleClientSite IOleClientSite;
    IDocHostUIHandler IDocHostUIHandler;
    LONG Ref;
    IDispatch *External;
} HOST_SITE;

#define EXTERNAL(iface) ((HOST_EXTERNAL *)((CHAR *)(iface) - offsetof(HOST_EXTERNAL, IDispatch)))
#define CLIENT(iface) ((HOST_SITE *)((CHAR *)(iface) - offsetof(HOST_SITE, IOleClientSite)))
#define HANDLER(iface) ((HOST_SITE *)((CHAR *)(iface) - offsetof(HOST_SITE, IDocHostUIHandler)))

static HRESULT WINAPI ExtQueryInterface(IDispatch *iface, REFIID Interface, VOID **Object)
{
    *Object = NULL;
    if (!IsEqualGUID(Interface, &IID_IUnknown) && !IsEqualGUID(Interface, &IID_IDispatch))
        return E_NOINTERFACE;
    *Object = iface;
    IDispatch_AddRef(iface);
    return S_OK;
}

static ULONG WINAPI ExtAddRef(IDispatch *iface) { return InterlockedIncrement(&EXTERNAL(iface)->Ref); }

static ULONG WINAPI ExtRelease(IDispatch *iface)
{
    HOST_EXTERNAL *This = EXTERNAL(iface);
    LONG Ref = InterlockedDecrement(&This->Ref);

    if (!Ref)
    {
        VariantClear(&This->Mode);
        VariantClear(&This->Result);
        HeapFree(GetProcessHeap(), 0, This);
    }
    return Ref;
}

static HRESULT WINAPI ExtGetTypeInfoCount(IDispatch *iface, UINT *Count) { *Count = 0; return S_OK; }
static HRESULT WINAPI ExtGetTypeInfo(IDispatch *iface, UINT Index, LCID Lcid, ITypeInfo **Info) { return E_NOTIMPL; }

static HRESULT WINAPI ExtGetIDsOfNames(IDispatch *iface, REFIID Riid, LPOLESTR *Names, UINT Count, LCID Lcid, DISPID *Ids)
{
    if (Count != 1 || wcscmp(Names[0], L"report"))
        return DISP_E_UNKNOWNNAME;
    Ids[0] = 1;
    return S_OK;
}

static HRESULT WINAPI ExtInvoke(IDispatch *iface, DISPID Id, REFIID Riid, LCID Lcid, WORD Flags, DISPPARAMS *Parameters,
                                VARIANT *Result, EXCEPINFO *Error, UINT *Argument)
{
    HOST_EXTERNAL *This = EXTERNAL(iface);

    if (Result)
        VariantInit(Result);
    if (Id != 1 || !(Flags & DISPATCH_METHOD))
        return DISP_E_MEMBERNOTFOUND;
    ok(Parameters->cArgs == 2, "external.report got %u arguments, expected 2\n", Parameters->cArgs);
    if (Parameters->cArgs == 2)
    {
        VariantCopy(&This->Mode, &Parameters->rgvarg[1]);
        VariantCopy(&This->Result, &Parameters->rgvarg[0]);
    }
    This->Calls++;
    return S_OK;
}

static const IDispatchVtbl HostExternalVtbl =
{
    .QueryInterface = ExtQueryInterface, .AddRef = ExtAddRef, .Release = ExtRelease,
    .GetTypeInfoCount = ExtGetTypeInfoCount, .GetTypeInfo = ExtGetTypeInfo, .GetIDsOfNames = ExtGetIDsOfNames,
    .Invoke = ExtInvoke
};

static HRESULT SiteQuery(HOST_SITE *This, REFIID Interface, VOID **Object)
{
    *Object = NULL;
    if (IsEqualGUID(Interface, &IID_IUnknown) || IsEqualGUID(Interface, &IID_IOleClientSite))
        *Object = &This->IOleClientSite;
    else if (IsEqualGUID(Interface, &IID_IDocHostUIHandler))
        *Object = &This->IDocHostUIHandler;
    if (!*Object)
        return E_NOINTERFACE;
    InterlockedIncrement(&This->Ref);
    return S_OK;
}

static ULONG SiteRelease(HOST_SITE *This)
{
    LONG Ref = InterlockedDecrement(&This->Ref);

    if (!Ref)
        HeapFree(GetProcessHeap(), 0, This);
    return Ref;
}

static HRESULT WINAPI ClientQueryInterface(IOleClientSite *iface, REFIID Interface, VOID **Object) { return SiteQuery(CLIENT(iface), Interface, Object); }
static ULONG WINAPI ClientAddRef(IOleClientSite *iface) { return InterlockedIncrement(&CLIENT(iface)->Ref); }
static ULONG WINAPI ClientRelease(IOleClientSite *iface) { return SiteRelease(CLIENT(iface)); }
static HRESULT WINAPI ClientSaveObject(IOleClientSite *iface) { return S_OK; }
static HRESULT WINAPI ClientGetMoniker(IOleClientSite *iface, DWORD Assign, DWORD Which, IMoniker **Moniker) { *Moniker = NULL; return E_NOTIMPL; }
static HRESULT WINAPI ClientGetContainer(IOleClientSite *iface, IOleContainer **Container) { *Container = NULL; return E_FAIL; }
static HRESULT WINAPI ClientShowObject(IOleClientSite *iface) { return S_OK; }
static HRESULT WINAPI ClientOnShowWindow(IOleClientSite *iface, BOOL Show) { return S_OK; }
static HRESULT WINAPI ClientRequestNewObjectLayout(IOleClientSite *iface) { return S_OK; }

static const IOleClientSiteVtbl HostClientVtbl =
{
    .QueryInterface = ClientQueryInterface, .AddRef = ClientAddRef, .Release = ClientRelease, .SaveObject = ClientSaveObject,
    .GetMoniker = ClientGetMoniker, .GetContainer = ClientGetContainer, .ShowObject = ClientShowObject,
    .OnShowWindow = ClientOnShowWindow, .RequestNewObjectLayout = ClientRequestNewObjectLayout
};

static HRESULT WINAPI HandlerQueryInterface(IDocHostUIHandler *iface, REFIID Interface, VOID **Object) { return SiteQuery(HANDLER(iface), Interface, Object); }
static ULONG WINAPI HandlerAddRef(IDocHostUIHandler *iface) { return InterlockedIncrement(&HANDLER(iface)->Ref); }
static ULONG WINAPI HandlerRelease(IDocHostUIHandler *iface) { return SiteRelease(HANDLER(iface)); }
static HRESULT WINAPI HandlerShowContextMenu(IDocHostUIHandler *iface, DWORD Id, POINT *Point, IUnknown *Reserved, IDispatch *Dispatch) { return S_FALSE; }
static HRESULT WINAPI HandlerGetHostInfo(IDocHostUIHandler *iface, DOCHOSTUIINFO *Info) { return E_NOTIMPL; }
static HRESULT WINAPI HandlerShowUI(IDocHostUIHandler *iface, DWORD Id, IOleInPlaceActiveObject *Active, IOleCommandTarget *Target,
                                    IOleInPlaceFrame *Frame, IOleInPlaceUIWindow *Window) { return S_OK; }
static HRESULT WINAPI HandlerHideUI(IDocHostUIHandler *iface) { return S_OK; }
static HRESULT WINAPI HandlerUpdateUI(IDocHostUIHandler *iface) { return S_OK; }
static HRESULT WINAPI HandlerEnableModeless(IDocHostUIHandler *iface, BOOL Enable) { return S_OK; }
static HRESULT WINAPI HandlerOnDocWindowActivate(IDocHostUIHandler *iface, BOOL Activate) { return S_OK; }
static HRESULT WINAPI HandlerOnFrameWindowActivate(IDocHostUIHandler *iface, BOOL Activate) { return S_OK; }
static HRESULT WINAPI HandlerResizeBorder(IDocHostUIHandler *iface, LPCRECT Border, IOleInPlaceUIWindow *Window, BOOL Frame) { return S_OK; }
static HRESULT WINAPI HandlerTranslateAccelerator(IDocHostUIHandler *iface, LPMSG Message, const GUID *Group, DWORD Id) { return S_FALSE; }
static HRESULT WINAPI HandlerGetOptionKeyPath(IDocHostUIHandler *iface, LPOLESTR *Key, DWORD Reserved) { *Key = NULL; return S_OK; }
static HRESULT WINAPI HandlerGetDropTarget(IDocHostUIHandler *iface, IDropTarget *Drop, IDropTarget **Result) { *Result = NULL; return E_NOTIMPL; }

static HRESULT WINAPI HandlerGetExternal(IDocHostUIHandler *iface, IDispatch **Dispatch)
{
    *Dispatch = HANDLER(iface)->External;
    IDispatch_AddRef(*Dispatch);
    return S_OK;
}

static HRESULT WINAPI HandlerTranslateUrl(IDocHostUIHandler *iface, DWORD Translate, LPWSTR In, LPWSTR *Out) { *Out = NULL; return S_FALSE; }
static HRESULT WINAPI HandlerFilterDataObject(IDocHostUIHandler *iface, IDataObject *In, IDataObject **Out) { *Out = NULL; return S_FALSE; }

static const IDocHostUIHandlerVtbl HostHandlerVtbl =
{
    .QueryInterface = HandlerQueryInterface, .AddRef = HandlerAddRef, .Release = HandlerRelease,
    .ShowContextMenu = HandlerShowContextMenu, .GetHostInfo = HandlerGetHostInfo, .ShowUI = HandlerShowUI, .HideUI = HandlerHideUI,
    .UpdateUI = HandlerUpdateUI, .EnableModeless = HandlerEnableModeless, .OnDocWindowActivate = HandlerOnDocWindowActivate,
    .OnFrameWindowActivate = HandlerOnFrameWindowActivate, .ResizeBorder = HandlerResizeBorder,
    .TranslateAccelerator = HandlerTranslateAccelerator, .GetOptionKeyPath = HandlerGetOptionKeyPath,
    .GetDropTarget = HandlerGetDropTarget, .GetExternal = HandlerGetExternal, .TranslateUrl = HandlerTranslateUrl,
    .FilterDataObject = HandlerFilterDataObject
};

static VOID LoadPage(IHTMLDocument2 *Document, const CHAR *Page)
{
    IPersistStreamInit *Persist = NULL;
    IStream *Stream = NULL;
    LARGE_INTEGER Zero;
    HRESULT hr;

    hr = IHTMLDocument2_QueryInterface(Document, &IID_IPersistStreamInit, (VOID **)&Persist);
    ok(hr == S_OK, "QueryInterface(IPersistStreamInit) returned %08lx\n", hr);
    if (FAILED(hr))
        return;
    hr = CreateStreamOnHGlobal(NULL, TRUE, &Stream);
    ok(hr == S_OK, "CreateStreamOnHGlobal returned %08lx\n", hr);
    if (SUCCEEDED(hr))
    {
        IStream_Write(Stream, Page, (ULONG)strlen(Page), NULL);
        Zero.QuadPart = 0;
        IStream_Seek(Stream, Zero, STREAM_SEEK_SET, NULL);
        hr = IPersistStreamInit_Load(Persist, Stream);
        ok(hr == S_OK, "IPersistStreamInit::Load returned %08lx\n", hr);
        IStream_Release(Stream);
    }
    IPersistStreamInit_Release(Persist);
}

START_TEST(DocumentHostObject)
{
    HOST_EXTERNAL *External;
    HOST_SITE *Site;
    IHTMLDocument2 *Document = NULL;
    IOleObject *Object = NULL;
    VARIANT Value;
    MSG Message;
    HRESULT hr;

    CoInitialize(NULL);
    External = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*External));
    Site = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*Site));
    ok(External && Site, "out of memory\n");
    if (!External || !Site)
    {
        CoUninitialize();
        return;
    }
    External->IDispatch.lpVtbl = &HostExternalVtbl;
    External->Ref = 1;
    Site->IOleClientSite.lpVtbl = &HostClientVtbl;
    Site->IDocHostUIHandler.lpVtbl = &HostHandlerVtbl;
    Site->Ref = 1;
    Site->External = &External->IDispatch;

    hr = CoCreateInstance(&CLSID_HTMLDocument, NULL, CLSCTX_INPROC_SERVER, &IID_IHTMLDocument2, (VOID **)&Document);
    ok(hr == S_OK, "CoCreateInstance(CLSID_HTMLDocument) returned %08lx\n", hr);
    if (SUCCEEDED(hr))
    {
        hr = IHTMLDocument2_QueryInterface(Document, &IID_IOleObject, (VOID **)&Object);
        ok(hr == S_OK, "QueryInterface(IOleObject) returned %08lx\n", hr);
        if (Object)
        {
            hr = IOleObject_SetClientSite(Object, &Site->IOleClientSite);
            ok(hr == S_OK, "IOleObject::SetClientSite returned %08lx\n", hr);
        }
        LoadPage(Document, HostObjectPage);
        while (!External->Calls)
        {
            MsgWaitForMultipleObjectsEx(0, NULL, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&Message);
                DispatchMessageW(&Message);
            }
        }

        ok(External->Calls == 1, "external.report was called %ld times, expected 1\n", External->Calls);
        VariantInit(&Value);
        hr = VariantChangeType(&Value, &External->Mode, 0, VT_I4);
        ok(hr == S_OK && V_I4(&Value) == 9, "documentMode is %ld (vt %u), expected 9\n",
           hr == S_OK ? V_I4(&Value) : -1, V_VT(&External->Mode));
        VariantClear(&Value);
        ok(V_VT(&External->Result) == VT_BSTR && !wcscmp(V_BSTR(&External->Result), L"1,1,0,1,0"),
           "host object shape is %S (vt %u), expected 1,1,0,1,0\n",
           V_VT(&External->Result) == VT_BSTR ? V_BSTR(&External->Result) : L"", V_VT(&External->Result));

        if (Object)
        {
            IOleObject_SetClientSite(Object, NULL);
            IOleObject_Release(Object);
        }
        IHTMLDocument2_Release(Document);
    }
    SiteRelease(Site);
    IDispatch_Release(&External->IDispatch);
    CoUninitialize();
}
