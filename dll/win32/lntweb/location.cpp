/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Location objects of the HTML document
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "documentp.h"


namespace lntweb
{
/* FIXME: the setters, reload, replace and assign of a released document's location do not navigate */
class StaticLocation final : public IHTMLLocation, public IDispatchEx
{
public:
    static HRESULT Create(const std::string &Url, IHTMLLocation **Location)
    {
        StaticLocation *Created;
        HRESULT hr;

        *Location = nullptr;
        Created = new (std::nothrow) StaticLocation;
        if (!Created)
            return E_OUTOFMEMORY;
        hr = CreateUri(Utf8ToWide(Url.empty() ? std::string("about:blank") : Url).c_str(), Uri_CREATE_ALLOW_RELATIVE, 0,
                       &Created->m_Uri);
        if (FAILED(hr))
        {
            Created->Release();
            return hr;
        }
        *Location = static_cast<IHTMLLocation *>(Created);
        return S_OK;
    }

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
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_Refs); }
    STDMETHODIMP_(ULONG) Release() override
    {
        LONG Refs = InterlockedDecrement(&m_Refs);

        assert(Refs >= 0);
        if (!Refs)
            delete this;
        return Refs;
    }

    STDMETHODIMP GetTypeInfoCount(UINT *Count) override { return BridgeTypeInfoCount(Count); }
    STDMETHODIMP GetTypeInfo(UINT Index, LCID, ITypeInfo **Info) override
    {
        return BridgeTypeInfo(DIID_DispHTMLLocation, Index, Info);
    }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override
    {
        return BridgeIds(IID_IHTMLLocation, Names, Count, Ids);
    }
    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                        UINT *ArgError) override
    {
        return BridgeInvoke(static_cast<IHTMLLocation *>(this), IID_IHTMLLocation, Id, Flags, Params, Result, Exception,
                            ArgError, nullptr);
    }

    STDMETHODIMP put_href(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_href(BSTR *p) override { return Part(Uri_PROPERTY_ABSOLUTE_URI, p); }
    STDMETHODIMP put_protocol(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_protocol(BSTR *p) override
    {
        HRESULT hr = Part(Uri_PROPERTY_SCHEME_NAME, p);

        if (hr == S_OK && *p)
        {
            std::wstring Protocol = std::wstring(*p) + L":";

            SysFreeString(*p);
            *p = SysAllocString(Protocol.c_str());
            hr = *p ? S_OK : E_OUTOFMEMORY;
        }
        return hr;
    }
    STDMETHODIMP put_host(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_host(BSTR *p) override
    {
        BSTR Port = nullptr;
        HRESULT hr = Part(Uri_PROPERTY_HOST, p);

        if (hr == S_OK && *p)
            hr = get_port(&Port);
        if (hr == S_OK && Port)
        {
            std::wstring Host = std::wstring(*p) + L":" + Port;

            SysFreeString(*p);
            *p = SysAllocString(Host.c_str());
            hr = *p ? S_OK : E_OUTOFMEMORY;
        }
        SysFreeString(Port);
        return hr;
    }
    STDMETHODIMP put_hostname(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_hostname(BSTR *p) override { return Part(Uri_PROPERTY_HOST, p); }
    STDMETHODIMP put_port(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_port(BSTR *p) override
    {
        BSTR Host = nullptr;
        DWORD Port = 0;
        HRESULT hr;

        if (!p)
            return E_POINTER;
        *p = nullptr;
        hr = Part(Uri_PROPERTY_HOST, &Host);
        if (hr != S_OK || !Host)
            return hr;
        SysFreeString(Host);
        hr = m_Uri->GetPort(&Port);
        if (hr != S_OK)
            return FAILED(hr) ? hr : S_OK;
        *p = SysAllocString(std::to_wstring(Port).c_str());
        return *p ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP put_pathname(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_pathname(BSTR *p) override
    {
        BSTR Path = nullptr;
        HRESULT hr;

        if (!p)
            return E_POINTER;
        *p = nullptr;
        hr = m_Uri->GetPath(&Path);
        if (FAILED(hr))
            return hr;
        *p = SysAllocString(Path && Path[0] == L'/' ? Path + 1 : Path ? Path : L"");
        SysFreeString(Path);
        return *p ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP put_search(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_search(BSTR *p) override { return Part(Uri_PROPERTY_QUERY, p); }
    STDMETHODIMP put_hash(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP get_hash(BSTR *p) override { return Part(Uri_PROPERTY_FRAGMENT, p); }
    STDMETHODIMP reload(VARIANT_BOOL) override { return E_ACCESSDENIED; }
    STDMETHODIMP replace(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP assign(BSTR) override { return E_ACCESSDENIED; }
    STDMETHODIMP toString(BSTR *String) override { return get_href(String); }

    STDMETHODIMP GetDispID(BSTR Name, DWORD, DISPID *Id) override { return GetIDsOfNames(IID_NULL, &Name, 1, 0, Id); }
    STDMETHODIMP InvokeEx(DISPID Id, LCID Lcid, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception,
                          IServiceProvider *) override
    {
        return Invoke(Id, IID_NULL, Lcid, Flags, Params, Result, Exception, nullptr);
    }
    STDMETHODIMP DeleteMemberByName(BSTR, DWORD) override { return E_ACCESSDENIED; }
    STDMETHODIMP DeleteMemberByDispID(DISPID) override { return E_ACCESSDENIED; }
    STDMETHODIMP GetMemberProperties(DISPID, DWORD, DWORD *) override { return E_ACCESSDENIED; }
    STDMETHODIMP GetMemberName(DISPID, BSTR *) override { return E_ACCESSDENIED; }
    STDMETHODIMP GetNextDispID(DWORD, DISPID, DISPID *) override { return E_ACCESSDENIED; }
    STDMETHODIMP GetNameSpaceParent(IUnknown **) override { return E_ACCESSDENIED; }

private:
    StaticLocation() = default;
    ~StaticLocation()
    {
        if (m_Uri)
            m_Uri->Release();
    }

    HRESULT Part(Uri_PROPERTY Property, BSTR *Value)
    {
        HRESULT hr;

        if (!Value)
            return E_POINTER;
        *Value = nullptr;
        hr = m_Uri->GetPropertyBSTR(Property, Value, 0);
        if (FAILED(hr))
            return hr;
        if (*Value && !**Value)
        {
            SysFreeString(*Value);
            *Value = nullptr;
        }
        return S_OK;
    }

    LONG m_Refs = 1;
    IUri *m_Uri = nullptr;
};

HRESULT
CurrentLocation(BridgeImplIHTMLWindow2 *Source, IHTMLLocation **Current)
{
    Window *Owner = static_cast<Window *>(Source);

    if (!Owner->Owner())
        return StaticLocation::Create(Owner->DetachedUrl(), Current);
    return Owner->Owner()->BridgeImplIHTMLDocument2::get_location(Current);
}

}
