/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     IHTMLAttributeCollection contents in document mode 8
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#define COBJMACROS
#define CONST_VTABLE
#include <apitest.h>
#include <objbase.h>
#include <oleauto.h>
#include <mshtml.h>
#include <mshtmdid.h>

static const CHAR Mode8Page[] =
    "<!DOCTYPE html><html><head><meta http-equiv=\"x-ua-compatible\" content=\"IE=8\"></head><body>"
    "<span id=\"s\" title=\"t\" foo=\"bar\"></span>"
    "<table><tbody><tr><td></td></tr></tbody></table>"
    "<button></button>"
    "</body></html>";

static VOID Pump(VOID)
{
    MSG Message;

    while (PeekMessageW(&Message, NULL, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }
}

static LONG ReadyState(IUnknown *Document)
{
    DISPPARAMS NoArgs = { NULL, NULL, 0, 0 };
    IDispatch *Dispatch = NULL;
    VARIANT Value;
    LONG State = -1;

    if (FAILED(IUnknown_QueryInterface(Document, &IID_IDispatch, (VOID **)&Dispatch)))
        return -1;
    VariantInit(&Value);
    if (SUCCEEDED(IDispatch_Invoke(Dispatch, DISPID_READYSTATE, &IID_NULL, LOCALE_SYSTEM_DEFAULT, DISPATCH_PROPERTYGET,
                                   &NoArgs, &Value, NULL, NULL)) && V_VT(&Value) == VT_I4)
        State = V_I4(&Value);
    VariantClear(&Value);
    IDispatch_Release(Dispatch);
    return State;
}

static VOID WaitComplete(IUnknown *Document)
{
    for (;;)
    {
        Pump();
        if (ReadyState(Document) == READYSTATE_COMPLETE)
            return;
        MsgWaitForMultipleObjectsEx(0, NULL, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}

static IHTMLDocument2 *LoadPage(const CHAR *Text)
{
    IHTMLDocument2 *Document = NULL;
    IPersistStreamInit *Persist = NULL;
    IStream *Stream = NULL;
    LARGE_INTEGER Zero = { { 0 } };
    HRESULT hr;

    hr = CoCreateInstance(&CLSID_HTMLDocument, NULL, CLSCTX_INPROC_SERVER, &IID_IHTMLDocument2, (VOID **)&Document);
    ok(hr == S_OK, "CoCreateInstance(CLSID_HTMLDocument) returned %08lx\n", hr);
    if (!Document)
        return NULL;
    hr = CreateStreamOnHGlobal(NULL, TRUE, &Stream);
    ok(hr == S_OK, "CreateStreamOnHGlobal returned %08lx\n", hr);
    if (Stream)
    {
        IStream_Write(Stream, Text, (ULONG)strlen(Text), NULL);
        IStream_Seek(Stream, Zero, STREAM_SEEK_SET, NULL);
    }
    hr = IHTMLDocument2_QueryInterface(Document, &IID_IPersistStreamInit, (VOID **)&Persist);
    ok(hr == S_OK, "QueryInterface(IPersistStreamInit) returned %08lx\n", hr);
    if (Persist && Stream)
    {
        hr = IPersistStreamInit_Load(Persist, Stream);
        ok(hr == S_OK, "IPersistStreamInit::Load returned %08lx\n", hr);
    }
    if (Stream)
        IStream_Release(Stream);
    if (Persist)
        IPersistStreamInit_Release(Persist);
    WaitComplete((IUnknown *)Document);
    return Document;
}

static BOOL SameObject(IUnknown *Left, IUnknown *Right)
{
    IUnknown *A = NULL, *B = NULL;
    BOOL Same;

    if (!Left || !Right)
        return Left == Right;
    IUnknown_QueryInterface(Left, &IID_IUnknown, (VOID **)&A);
    IUnknown_QueryInterface(Right, &IID_IUnknown, (VOID **)&B);
    Same = A && A == B;
    if (A)
        IUnknown_Release(A);
    if (B)
        IUnknown_Release(B);
    return Same;
}

static IHTMLAttributeCollection *Attributes(IHTMLDocument2 *Document, LPCWSTR Id)
{
    IHTMLDocument3 *Document3 = NULL;
    IHTMLElement *Element = NULL;
    IHTMLDOMNode *Node = NULL;
    IDispatch *Dispatch = NULL;
    IHTMLAttributeCollection *Collection = NULL;
    BSTR Name = SysAllocString(Id);
    HRESULT hr;

    IHTMLDocument2_QueryInterface(Document, &IID_IHTMLDocument3, (VOID **)&Document3);
    if (Document3)
    {
        IHTMLDocument3_getElementById(Document3, Name, &Element);
        if (!Element)
        {
            IHTMLElementCollection *Tags = NULL;
            IDispatch *First = NULL;
            VARIANT Index, Unused;

            IHTMLDocument3_getElementsByTagName(Document3, Name, &Tags);
            if (Tags)
            {
                V_VT(&Index) = VT_I4;
                V_I4(&Index) = 0;
                V_VT(&Unused) = VT_EMPTY;
                IHTMLElementCollection_item(Tags, Index, Unused, &First);
                if (First)
                {
                    IDispatch_QueryInterface(First, &IID_IHTMLElement, (VOID **)&Element);
                    IDispatch_Release(First);
                }
                IHTMLElementCollection_Release(Tags);
            }
        }
        IHTMLDocument3_Release(Document3);
    }
    SysFreeString(Name);
    ok(Element != NULL, "no element %ls\n", Id);
    if (!Element)
        return NULL;
    IHTMLElement_QueryInterface(Element, &IID_IHTMLDOMNode, (VOID **)&Node);
    IHTMLElement_Release(Element);
    ok(Node != NULL, "no IHTMLDOMNode on %ls\n", Id);
    if (!Node)
        return NULL;
    hr = IHTMLDOMNode_get_attributes(Node, &Dispatch);
    IHTMLDOMNode_Release(Node);
    ok(hr == S_OK && Dispatch != NULL, "get_attributes on %ls returned %08lx, %p\n", Id, hr, Dispatch);
    if (!Dispatch)
        return NULL;
    IDispatch_QueryInterface(Dispatch, &IID_IHTMLAttributeCollection, (VOID **)&Collection);
    IDispatch_Release(Dispatch);
    ok(Collection != NULL, "no IHTMLAttributeCollection on %ls\n", Id);
    return Collection;
}

static IHTMLDOMAttribute *Item(IHTMLAttributeCollection *Collection, LONG Index)
{
    IDispatch *Dispatch = NULL;
    IHTMLDOMAttribute *Attribute = NULL;
    VARIANT Which;
    HRESULT hr;

    V_VT(&Which) = VT_I4;
    V_I4(&Which) = Index;
    hr = IHTMLAttributeCollection_item(Collection, &Which, &Dispatch);
    ok(hr == S_OK && Dispatch != NULL, "item(%ld) returned %08lx, %p\n", Index, hr, Dispatch);
    if (!Dispatch)
        return NULL;
    IDispatch_QueryInterface(Dispatch, &IID_IHTMLDOMAttribute, (VOID **)&Attribute);
    IDispatch_Release(Dispatch);
    ok(Attribute != NULL, "item(%ld) is not an IHTMLDOMAttribute\n", Index);
    return Attribute;
}

static VOID CheckAttribute(IHTMLDOMAttribute *Attribute, LPCWSTR What, LPCWSTR Name, LPCWSTR Value, VARIANT_BOOL Specified)
{
    BSTR NodeName = NULL;
    VARIANT NodeValue;
    VARIANT_BOOL IsSpecified = VARIANT_FALSE;
    HRESULT hr;

    if (!Attribute)
        return;
    hr = IHTMLDOMAttribute_get_nodeName(Attribute, &NodeName);
    ok(hr == S_OK && NodeName && !wcscmp(NodeName, Name), "%ls: nodeName = %ls, expected %ls\n", What, NodeName ? NodeName : L"(null)", Name);
    SysFreeString(NodeName);
    VariantInit(&NodeValue);
    hr = IHTMLDOMAttribute_get_nodeValue(Attribute, &NodeValue);
    ok(hr == S_OK && V_VT(&NodeValue) == VT_BSTR && V_BSTR(&NodeValue) && !wcscmp(V_BSTR(&NodeValue), Value),
       "%ls: nodeValue vt %u = %ls, expected %ls\n", What, V_VT(&NodeValue),
       V_VT(&NodeValue) == VT_BSTR && V_BSTR(&NodeValue) ? V_BSTR(&NodeValue) : L"(not a string)", Value);
    VariantClear(&NodeValue);
    hr = IHTMLDOMAttribute_get_specified(Attribute, &IsSpecified);
    ok(hr == S_OK && IsSpecified == Specified, "%ls: specified = %d, expected %d\n", What, IsSpecified, Specified);
}

static LONG Length(IHTMLAttributeCollection *Collection)
{
    LONG Count = -1;
    HRESULT hr;

    hr = IHTMLAttributeCollection_get_length(Collection, &Count);
    ok(hr == S_OK, "get_length returned %08lx\n", hr);
    return Count;
}

static VOID TestParsed(IHTMLDocument2 *Document)
{
    IHTMLAttributeCollection *Collection = Attributes(Document, L"s"), *Again;
    IHTMLAttributeCollection2 *Collection2 = NULL;
    IHTMLDOMAttribute *First, *Named = NULL;
    BSTR Name;
    LONG Count;

    if (!Collection)
        return;
    Count = Length(Collection);
    ok(Count == 3, "parsed span attributes length = %ld\n", Count);
    First = Item(Collection, 0);
    CheckAttribute(First, L"parsed id", L"id", L"s", VARIANT_TRUE);
    IHTMLAttributeCollection_QueryInterface(Collection, &IID_IHTMLAttributeCollection2, (VOID **)&Collection2);
    ok(Collection2 != NULL, "no IHTMLAttributeCollection2\n");
    if (Collection2)
    {
        Name = SysAllocString(L"id");
        IHTMLAttributeCollection2_getNamedItem(Collection2, Name, &Named);
        SysFreeString(Name);
        ok(SameObject((IUnknown *)Named, (IUnknown *)First), "getNamedItem(id) is not attributes[0]\n");
        if (Named)
            IHTMLDOMAttribute_Release(Named);
        IHTMLAttributeCollection2_Release(Collection2);
    }
    Again = Attributes(Document, L"s");
    ok(SameObject((IUnknown *)Again, (IUnknown *)Collection), "attributes is not the same object\n");
    if (Again)
        IHTMLAttributeCollection_Release(Again);
    if (First)
        IHTMLDOMAttribute_Release(First);
    IHTMLAttributeCollection_Release(Collection);
}

static VOID TestDefaults(IHTMLDocument2 *Document)
{
    IHTMLAttributeCollection *Collection;
    IHTMLDOMAttribute *Attribute;
    LONG Count;

    Collection = Attributes(Document, L"td");
    if (Collection)
    {
        Count = Length(Collection);
        ok(Count == 2, "td attributes length = %ld\n", Count);
        Attribute = Item(Collection, 0);
        CheckAttribute(Attribute, L"td attributes[0]", L"rowSpan", L"1", VARIANT_FALSE);
        if (Attribute)
            IHTMLDOMAttribute_Release(Attribute);
        Attribute = Item(Collection, 1);
        CheckAttribute(Attribute, L"td attributes[1]", L"colSpan", L"1", VARIANT_FALSE);
        if (Attribute)
            IHTMLDOMAttribute_Release(Attribute);
        IHTMLAttributeCollection_Release(Collection);
    }
    Collection = Attributes(Document, L"button");
    if (Collection)
    {
        Count = Length(Collection);
        ok(Count == 1, "button attributes length = %ld\n", Count);
        Attribute = Item(Collection, 0);
        CheckAttribute(Attribute, L"button attributes[0]", L"type", L"submit", VARIANT_TRUE);
        if (Attribute)
            IHTMLDOMAttribute_Release(Attribute);
        IHTMLAttributeCollection_Release(Collection);
    }
}

START_TEST(HTMLAttributeCollection)
{
    IHTMLDocument2 *Document;

    OleInitialize(NULL);
    Document = LoadPage(Mode8Page);
    if (Document)
    {
        TestParsed(Document);
        TestDefaults(Document);
        IHTMLDocument2_Release(Document);
    }
    OleUninitialize();
}
