/*
 * PROJECT:     LiberNT HTML document
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Script bridges of the mshtml dual interfaces
 * COPYRIGHT:   Copyright 2026 Eitan Hadar
 */

#include "lntwebp.h"

#include <ole2.h>
#include <ocidl.h>
#include <mshtml.h>
#include <cassert>
#include <type_traits>

#include "bridges.h"

namespace lntweb
{

#include "bridges.inc"

#define LNTWEB_BRIDGE_ENTRY(Name)                                                                                  \
    { #Name, &__uuidof(Name), [](BridgeOwner *Owner) -> BridgeBase * {                                             \
          return new (std::nothrow) Bridge##Name(Owner);                                                           \
      } },

static const BridgeEntry Bridges[] = { LNTWEB_BRIDGES(LNTWEB_BRIDGE_ENTRY) };

static void
BridgeTrace(const std::string &Text)
{
    OutputDebugStringA(("lntweb: " + Text + "\n").c_str());
}

const BridgeEntry *
FindBridge(REFIID Iid)
{
    for (const BridgeEntry &Entry : Bridges)
    {
        if (IsEqualIID(*Entry.Iid, Iid))
            return &Entry;
    }
    return nullptr;
}

const BridgeEntry *
FindBridge(const std::string &Name)
{
    for (const BridgeEntry &Entry : Bridges)
    {
        if (Name == Entry.Name)
            return &Entry;
    }
    return nullptr;
}

static ITypeLib *
MshtmlTypeLib()
{
    static ITypeLib *Library;
    ITypeLib *Loaded = nullptr;

    if (Library)
        return Library;
    if (FAILED(LoadRegTypeLib(LIBID_MSHTML, 4, 0, LOCALE_SYSTEM_DEFAULT, &Loaded)))
    {
        BridgeTrace("mshtml type library not registered");
        return nullptr;
    }
    if (InterlockedCompareExchangePointer((PVOID *)&Library, Loaded, nullptr))
        Loaded->Release();
    return Library;
}

static HRESULT
InterfaceTypeInfo(REFIID Iid, ITypeInfo **Info, bool Vtable)
{
    ITypeLib *Library = MshtmlTypeLib();
    ITypeInfo *Found = nullptr;
    ITypeInfo *Interface = nullptr;
    TYPEATTR *Attributes = nullptr;
    HREFTYPE Reference;
    HRESULT Status;

    *Info = nullptr;
    if (!Library)
        return TYPE_E_LIBNOTREGISTERED;
    Status = Library->GetTypeInfoOfGuid(Iid, &Found);
    if (FAILED(Status))
        return Status;
    if (Vtable && SUCCEEDED(Found->GetTypeAttr(&Attributes)))
    {
        bool Dual = Attributes->typekind == TKIND_DISPATCH && (Attributes->wTypeFlags & TYPEFLAG_FDUAL);
        Found->ReleaseTypeAttr(Attributes);
        if (Dual && SUCCEEDED(Found->GetRefTypeOfImplType((UINT)-1, &Reference)) &&
            SUCCEEDED(Found->GetRefTypeInfo(Reference, &Interface)))
        {
            Found->Release();
            Found = Interface;
        }
    }
    *Info = Found;
    return S_OK;
}

HRESULT
BridgeTypeInfo(REFIID Iid, UINT Index, ITypeInfo **Info)
{
    if (!Info)
        return E_INVALIDARG;
    *Info = nullptr;
    if (Index)
        return DISP_E_BADINDEX;
    return InterfaceTypeInfo(Iid, Info, false);
}

HRESULT
BridgeEventId(REFIID Events, const std::string &Type, DISPID *Id)
{
    ITypeInfo *Info = nullptr;
    std::wstring Name = L"on";
    LPOLESTR Names[1];
    HRESULT Status;

    assert(Id);
    for (char Character : Type)
        Name += (WCHAR)(unsigned char)Character;
    Names[0] = &Name[0];
    Status = InterfaceTypeInfo(Events, &Info, false);
    if (FAILED(Status))
        return Status;
    Status = Info->GetIDsOfNames(Names, 1, Id);
    Info->Release();
    return Status;
}

HRESULT
BridgeNamedTypeInfo(const std::wstring &Name, ITypeInfo **Info)
{
    ITypeLib *Library = MshtmlTypeLib();
    ITypeInfo *Found[8] = {};
    MEMBERID Members[8];
    USHORT Count = ARRAYSIZE(Found);
    std::wstring Buffer = Name;
    HRESULT Status;

    assert(Info);
    *Info = nullptr;
    if (!Library)
        return TYPE_E_LIBNOTREGISTERED;
    if (Name.empty())
        return TYPE_E_ELEMENTNOTFOUND;
    Status = Library->FindName(&Buffer[0], 0, Found, Members, &Count);
    if (FAILED(Status))
        return Status;
    for (USHORT Index = 0; Index < Count; Index++)
    {
        if (!*Info && Members[Index] == MEMBERID_NIL)
            *Info = Found[Index];
        else if (Found[Index])
            Found[Index]->Release();
    }
    return *Info ? S_OK : TYPE_E_ELEMENTNOTFOUND;
}

HRESULT
BridgeIds(REFIID Iid, LPOLESTR *Names, UINT Count, DISPID *Ids)
{
    ITypeInfo *Info;
    HRESULT Status;

    if (!Names || !Ids)
        return E_INVALIDARG;
    if (!Count)
        return S_OK;
    Status = InterfaceTypeInfo(Iid, &Info, false);
    if (FAILED(Status))
        return Status;
    Status = DispGetIDsOfNames(Info, Names, 1, Ids);
    Info->Release();
    return Status;
}

HRESULT
BridgeInvoke(void *Object, REFIID Iid, DISPID Id, WORD Flags, DISPPARAMS *Params, VARIANT *Result,
             EXCEPINFO *Exception, UINT *ArgError)
{
    ITypeInfo *Info;
    HRESULT Status;

    Status = InterfaceTypeInfo(Iid, &Info, true);
    if (FAILED(Status))
        return Status;
    Status = DispInvoke(Object, Info, Id, Flags, Params, Result, Exception, ArgError);
    Info->Release();
    return Status;
}

HRESULT
BridgeUnsupported(const char *Interface, const char *Name)
{
    BridgeTrace(std::string("E_NOTIMPL ") + Interface + "::" + Name);
    return E_NOTIMPL;
}

HRESULT
BridgeOutType(HRESULT Status, VARIANT &Result, VARTYPE Type, VARIANT *Converted)
{
    VariantInit(Converted);
    if (FAILED(Status))
    {
        VariantClear(&Result);
        return Status;
    }
    if (V_VT(&Result) == VT_EMPTY || V_VT(&Result) == VT_NULL)
        return S_FALSE;
    Status = VariantChangeType(Converted, &Result, 0, Type);
    VariantClear(&Result);
    return SUCCEEDED(Status) ? S_OK : S_FALSE;
}

HRESULT
BridgeOutObject(HRESULT Status, VARIANT &Result, REFIID Iid, void **Value)
{
    *Value = nullptr;
    if (FAILED(Status))
    {
        VariantClear(&Result);
        return Status;
    }
    if ((V_VT(&Result) == VT_DISPATCH || V_VT(&Result) == VT_UNKNOWN) && V_UNKNOWN(&Result))
    {
        Status = V_UNKNOWN(&Result)->QueryInterface(Iid, Value);
        VariantClear(&Result);
        return Status;
    }
    VariantClear(&Result);
    return S_OK;
}

}
