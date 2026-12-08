/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Child documents of iframe elements and modal HTML dialogs
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "lntwebp.h"

#include <ole2.h>
#include <oleidl.h>
#include <ocidl.h>
#include <mshtml.h>
#include <urlmon.h>
#include <algorithm>
#include <cassert>
#include <cmath>

#define LNTWEB_DIALOG_CLASS L"Internet Explorer_TridentDlgFrame"
#define LNTWEB_DIALOG_MIN_WIDTH 250
#define LNTWEB_DIALOG_MIN_HEIGHT 100
#define LNTWEB_DIALOG_STYLE (WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN)
#define LNTWEB_DIALOG_EX_STYLE WS_EX_DLGMODALFRAME

extern "C" HRESULT WINAPI LntWebCreateDocument(IUnknown *Outer, REFIID Iid, void **Object);

namespace lntweb
{

class FrameSite : public IOleClientSite, public IOleInPlaceSite
{
public:
    explicit FrameSite(HWND View) : m_View(View) {}

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override
    {
        if (!Object)
            return E_POINTER;
        if (IsEqualIID(Iid, IID_IUnknown) || IsEqualIID(Iid, IID_IOleClientSite))
            *Object = static_cast<IOleClientSite *>(this);
        else if (IsEqualIID(Iid, IID_IOleWindow) || IsEqualIID(Iid, IID_IOleInPlaceSite))
            *Object = static_cast<IOleInPlaceSite *>(this);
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

    STDMETHODIMP SaveObject() override { return S_OK; }
    STDMETHODIMP GetMoniker(DWORD, DWORD, IMoniker **Moniker) override
    {
        if (Moniker)
            *Moniker = nullptr;
        return E_NOTIMPL;
    }
    STDMETHODIMP GetContainer(IOleContainer **Container) override
    {
        if (Container)
            *Container = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP ShowObject() override { return S_OK; }
    STDMETHODIMP OnShowWindow(BOOL) override { return S_OK; }
    STDMETHODIMP RequestNewObjectLayout() override { return E_NOTIMPL; }

    STDMETHODIMP GetWindow(HWND *Window) override
    {
        if (!Window)
            return E_POINTER;
        *Window = m_View;
        return S_OK;
    }
    STDMETHODIMP ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP CanInPlaceActivate() override { return S_OK; }
    STDMETHODIMP OnInPlaceActivate() override { return S_OK; }
    STDMETHODIMP OnUIActivate() override { return S_OK; }
    STDMETHODIMP GetWindowContext(IOleInPlaceFrame **Frame, IOleInPlaceUIWindow **Document, LPRECT Position,
                                  LPRECT Clip, LPOLEINPLACEFRAMEINFO) override
    {
        if (Frame)
            *Frame = nullptr;
        if (Document)
            *Document = nullptr;
        if (Position)
            SetRectEmpty(Position);
        if (Clip)
            SetRectEmpty(Clip);
        return E_NOTIMPL;
    }
    STDMETHODIMP Scroll(SIZE) override { return E_NOTIMPL; }
    STDMETHODIMP OnUIDeactivate(BOOL) override { return S_OK; }
    STDMETHODIMP OnInPlaceDeactivate() override { return S_OK; }
    STDMETHODIMP DiscardUndoState() override { return S_OK; }
    STDMETHODIMP DeactivateAndUndo() override { return S_OK; }
    STDMETHODIMP OnPosRectChange(LPCRECT) override { return S_OK; }

private:
    virtual ~FrameSite() = default;

    LONG m_Refs = 1;
    HWND m_View;
};

struct ChildFrame
{
    FrameSite *Site = nullptr;
    IOleObject *Object = nullptr;
    IOleInPlaceObject *InPlace = nullptr;
    IHTMLWindow2 *Window = nullptr;
    double Handle = -1;
};

class ChildFrames
{
public:
    std::map<std::string, ChildFrame> Items;
};

static void
ReleaseFrame(ChildFrame &Frame)
{
    if (Frame.InPlace)
    {
        Frame.InPlace->InPlaceDeactivate();
        Frame.InPlace->Release();
    }
    if (Frame.Object)
    {
        Frame.Object->Close(OLECLOSE_NOSAVE);
        Frame.Object->SetClientSite(nullptr);
        Frame.Object->Release();
    }
    if (Frame.Window)
        Frame.Window->Release();
    if (Frame.Site)
        Frame.Site->Release();
    Frame = ChildFrame();
}

static HRESULT
LoadFrame(IOleObject *Object, const std::string &Url)
{
    IPersistStreamInit *Blank = nullptr;
    IPersistMoniker *Persist = nullptr;
    IMoniker *Moniker = nullptr;
    HRESULT hr;

    if (Url.empty() || Url == "about:blank")
    {
        hr = Object->QueryInterface(IID_IPersistStreamInit, (void **)&Blank);
        if (FAILED(hr))
            return hr;
        hr = Blank->InitNew();
        Blank->Release();
        return hr;
    }
    hr = CreateURLMonikerEx(nullptr, Utf8ToWide(Url).c_str(), &Moniker, URL_MK_UNIFORM);
    if (FAILED(hr))
        return hr;
    hr = Object->QueryInterface(IID_IPersistMoniker, (void **)&Persist);
    if (SUCCEEDED(hr))
    {
        hr = Persist->Load(FALSE, Moniker, nullptr, 0);
        Persist->Release();
    }
    Moniker->Release();
    return hr;
}

ChildFrames *
CreateChildFrames()
{
    return new (std::nothrow) ChildFrames;
}

void
DestroyChildFrames(ChildFrames *Frames)
{
    if (!Frames)
        return;
    std::map<std::string, ChildFrame> Items;
    Items.swap(Frames->Items);
    for (auto &Entry : Items)
        ReleaseFrame(Entry.second);
    assert(Frames->Items.empty());
    delete Frames;
}

void
AttachChildFrame(ChildFrames *Frames, HWND View, ViewSink *Sink, FrameRequest &Request)
{
    IHTMLDocument2 *Document = nullptr;
    RECT Empty = {};
    ChildFrame Frame;
    HRESULT hr;

    assert(Frames && Sink && IsWindow(View));
    auto Found = Frames->Items.find(Request.Id);
    if (Found != Frames->Items.end())
    {
        Request.Handle = Found->second.Handle;
        return;
    }
    if (FAILED(LntWebCreateDocument(nullptr, IID_IOleObject, (void **)&Frame.Object)) || !Frame.Object)
        return;
    Frame.Site = new (std::nothrow) FrameSite(View);
    if (!Frame.Site)
    {
        ReleaseFrame(Frame);
        return;
    }
    Frame.Object->SetClientSite(Frame.Site);
    hr = LoadFrame(Frame.Object, Request.Url);
    if (SUCCEEDED(hr))
        hr = Frame.Object->DoVerb(OLEIVERB_INPLACEACTIVATE, nullptr, Frame.Site, 0, View, &Empty);
    if (SUCCEEDED(hr))
        hr = Frame.Object->QueryInterface(IID_IOleInPlaceObject, (void **)&Frame.InPlace);
    if (SUCCEEDED(hr))
        hr = Frame.Object->QueryInterface(IID_IHTMLDocument2, (void **)&Document);
    if (SUCCEEDED(hr))
    {
        hr = Document->get_parentWindow(&Frame.Window);
        Document->Release();
    }
    if (FAILED(hr) || !Frame.Window)
    {
        ReleaseFrame(Frame);
        return;
    }
    Frame.Handle = Sink->HostObject(Frame.Window);
    if (Frame.Handle <= 0)
    {
        ReleaseFrame(Frame);
        return;
    }
    Request.Handle = Frame.Handle;
    Frames->Items.emplace(Request.Id, Frame);
}

static litehtml::element::ptr
FindElement(const litehtml::element::ptr &Element, const std::string &Id)
{
    const char *Value = Element->get_attr("data-lntid");

    if (Value && Id == Value)
        return Element;
    for (const auto &Child : Element->children())
    {
        litehtml::element::ptr Found = FindElement(Child, Id);
        if (Found)
            return Found;
    }
    return nullptr;
}

void
PlaceChildFrames(ChildFrames *Frames, const std::shared_ptr<litehtml::document> &Document, int ScrollY)
{
    assert(Frames);
    for (auto &Entry : Frames->Items)
    {
        litehtml::element::ptr Element = Document && Document->root() ? FindElement(Document->root(), Entry.first) : nullptr;
        RECT Rect = {};

        /* FIXME: frame elements of a frameset get no layout box, so their documents stay hidden */
        if (Element && Element->get_render_item() && Element->css().get_display() != litehtml::display_none)
        {
            litehtml::position Place = Element->get_placement();

            Rect.left = (LONG)std::lround(Place.x);
            Rect.top = (LONG)std::lround(Place.y) - ScrollY;
            Rect.right = Rect.left + (LONG)std::lround(Place.width);
            Rect.bottom = Rect.top + (LONG)std::lround(Place.height);
        }
        assert(Entry.second.InPlace);
        Entry.second.InPlace->SetObjectRects(&Rect, &Rect);
    }
}

struct DialogState
{
    HWND View = nullptr;
    bool Done = false;
};

static LRESULT CALLBACK
DialogProc(HWND Hwnd, UINT Message, WPARAM WParam, LPARAM LParam)
{
    DialogState *State = (DialogState *)GetWindowLongPtrW(Hwnd, GWLP_USERDATA);

    switch (Message)
    {
        case WM_SIZE:
            if (State && State->View)
                MoveWindow(State->View, 0, 0, LOWORD(LParam), HIWORD(LParam), TRUE);
            return 0;
        case WM_CLOSE:
            if (State)
            {
                State->Done = true;
                return 0;
            }
            break;
        case WM_DESTROY:
            if (State)
            {
                State->Done = true;
                State->View = nullptr;
            }
            break;
    }
    return DefWindowProcW(Hwnd, Message, WParam, LParam);
}

static bool
Primitive(const ScriptValue &Value)
{
    switch (Value.Type)
    {
        case ScriptValue::Kind::Undefined:
        case ScriptValue::Kind::Null:
        case ScriptValue::Kind::Boolean:
        case ScriptValue::Kind::Number:
        case ScriptValue::Kind::String:
            return true;
        default:
            return false;
    }
}

void
ShowModalDialog(HWND View, const LNTWEB_HOST &Host, ModalRequest &Request)
{
    WNDCLASSEXW Class = { sizeof(Class) };
    LNTWEB_HOST Child = Host;
    DocumentInfo Info;
    DialogState State;
    PSTR Data = nullptr;
    SIZE_T Length = 0;
    RECT Client, Outer, Current, Work;
    HWND Owner = GetAncestor(View, GA_ROOT), Frame;
    bool OwnerEnabled;
    ScriptValue Value;

    assert(Primitive(Request.Arguments));
    Request.Result = ScriptValue();
    if (!Host.Fetch || !Host.Fetch(Host.Context, Request.Url.c_str(), &Data, &Length))
        return;
    /* FIXME: the dialog document is read as UTF-8 whatever its declared charset */
    std::string Html(Data ? Data : "", Data ? Length : 0);
    if (Data && Host.Free)
        Host.Free(Host.Context, Data);
    if (!GetClassInfoExW(Module, LNTWEB_DIALOG_CLASS, &Class))
    {
        Class.cbSize = sizeof(Class);
        Class.lpfnWndProc = DialogProc;
        Class.hInstance = Module;
        Class.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        Class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        Class.lpszClassName = LNTWEB_DIALOG_CLASS;
        if (!RegisterClassExW(&Class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return;
    }
    /* FIXME: the dialog caption does not follow the document title */
    /* FIXME: the default dialog size is INFO_NEEDED; the system default window size stands in */
    Frame = CreateWindowExW(LNTWEB_DIALOG_EX_STYLE, LNTWEB_DIALOG_CLASS, L"", LNTWEB_DIALOG_STYLE, CW_USEDEFAULT,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, Owner, nullptr, Module, nullptr);
    if (!Frame)
        return;
    SetWindowLongPtrW(Frame, GWLP_USERDATA, (LONG_PTR)&State);
    GetClientRect(Frame, &Client);
    GetWindowRect(Frame, &Current);
    int Width = std::isnan(Request.Width) ? (int)Client.right
                                          : std::max((int)std::lround(Request.Width), LNTWEB_DIALOG_MIN_WIDTH);
    int Height = std::isnan(Request.Height) ? (int)Client.bottom
                                            : std::max((int)std::lround(Request.Height), LNTWEB_DIALOG_MIN_HEIGHT);
    Outer = { 0, 0, Width, Height };
    AdjustWindowRectEx(&Outer, LNTWEB_DIALOG_STYLE, FALSE, LNTWEB_DIALOG_EX_STYLE);
    int OuterWidth = Outer.right - Outer.left, OuterHeight = Outer.bottom - Outer.top;
    int X = Current.left, Y = Current.top;
    if (Request.Center && SystemParametersInfoW(SPI_GETWORKAREA, 0, &Work, 0))
    {
        X = Work.left + (Work.right - Work.left - OuterWidth) / 2;
        Y = Work.top + (Work.bottom - Work.top - OuterHeight) / 2;
    }
    if (!std::isnan(Request.Left))
        X = (int)std::lround(Request.Left);
    if (!std::isnan(Request.Top))
        Y = (int)std::lround(Request.Top);
    SetWindowPos(Frame, nullptr, X, Y, OuterWidth, OuterHeight, SWP_NOZORDER | SWP_NOACTIVATE);

    Child.Navigate = nullptr;
    Child.Hover = nullptr;
    State.View = LntWebCreate(Frame, 1, &Child);
    if (!State.View)
    {
        SetWindowLongPtrW(Frame, GWLP_USERDATA, 0);
        DestroyWindow(Frame);
        return;
    }
    GetClientRect(Frame, &Client);
    MoveWindow(State.View, 0, 0, Client.right, Client.bottom, FALSE);
    Info.Dialog = true;
    Info.DialogArguments = Request.Arguments;
    LoadView(State.View, Html, Request.Url, true, Info);

    OwnerEnabled = Owner && IsWindowEnabled(Owner);
    if (OwnerEnabled)
        EnableWindow(Owner, FALSE);
    ShowWindow(Frame, SW_SHOWNORMAL);
    while (!State.Done)
    {
        MSG Message;
        BOOL Got = GetMessageW(&Message, nullptr, 0, 0);

        if (Got <= 0)
        {
            if (!Got)
                PostQuitMessage((int)Message.wParam);
            break;
        }
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }
    if (State.View && EvaluateScript(ViewScript(State.View), "__lntDialogResult()", Value) && Primitive(Value))
        Request.Result = Value;
    if (OwnerEnabled)
        EnableWindow(Owner, TRUE);
    if (IsWindow(Frame))
    {
        SetWindowLongPtrW(Frame, GWLP_USERDATA, 0);
        DestroyWindow(Frame);
    }
}

}
