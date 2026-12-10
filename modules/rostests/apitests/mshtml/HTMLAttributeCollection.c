/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Named items of IHTMLAttributeCollection in document mode 8: the parsed attributes with their
 *              specified and expando flags, looked up by name and through item. Windows 11 lists every
 *              attribute of a parsed element (about 130), so only named items are checked here.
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

static IHTMLAttributeCollection *Attributes(IHTMLDocument2 *Document, LPCWSTR Tag)
{
    IHTMLDocument3 *Document3 = NULL;
    IHTMLElementCollection *Tags = NULL;
    IDispatch *First = NULL;
    IHTMLElement *Element = NULL;
    IHTMLDOMNode *Node = NULL;
    IDispatch *Dispatch = NULL;
    IHTMLAttributeCollection *Collection = NULL;
    VARIANT Index, Unused;
    BSTR Name = SysAllocString(Tag);
    HRESULT hr;

    IHTMLDocument2_QueryInterface(Document, &IID_IHTMLDocument3, (VOID **)&Document3);
    if (Document3)
    {
        IHTMLDocument3_getElementsByTagName(Document3, Name, &Tags);
        IHTMLDocument3_Release(Document3);
    }
    SysFreeString(Name);
    ok(Tags != NULL, "no %ls elements\n", Tag);
    if (!Tags)
        return NULL;
    V_VT(&Index) = VT_I4;
    V_I4(&Index) = 0;
    V_VT(&Unused) = VT_EMPTY;
    IHTMLElementCollection_item(Tags, Index, Unused, &First);
    IHTMLElementCollection_Release(Tags);
    if (First)
    {
        IDispatch_QueryInterface(First, &IID_IHTMLElement, (VOID **)&Element);
        IDispatch_Release(First);
    }
    ok(Element != NULL, "no %ls element\n", Tag);
    if (!Element)
        return NULL;
    IHTMLElement_QueryInterface(Element, &IID_IHTMLDOMNode, (VOID **)&Node);
    IHTMLElement_Release(Element);
    ok(Node != NULL, "no IHTMLDOMNode on %ls\n", Tag);
    if (!Node)
        return NULL;
    hr = IHTMLDOMNode_get_attributes(Node, &Dispatch);
    IHTMLDOMNode_Release(Node);
    ok(hr == S_OK && Dispatch != NULL, "get_attributes on %ls returned %08lx, %p\n", Tag, hr, Dispatch);
    if (!Dispatch)
        return NULL;
    IDispatch_QueryInterface(Dispatch, &IID_IHTMLAttributeCollection, (VOID **)&Collection);
    IDispatch_Release(Dispatch);
    ok(Collection != NULL, "no IHTMLAttributeCollection on %ls\n", Tag);
    return Collection;
}

static IHTMLDOMAttribute *NamedItem(IHTMLAttributeCollection *Collection, LPCWSTR Name)
{
    IHTMLAttributeCollection2 *Collection2 = NULL;
    IHTMLDOMAttribute *Attribute = NULL;
    BSTR NameBstr = SysAllocString(Name);

    IHTMLAttributeCollection_QueryInterface(Collection, &IID_IHTMLAttributeCollection2, (VOID **)&Collection2);
    ok(Collection2 != NULL, "no IHTMLAttributeCollection2\n");
    if (Collection2)
    {
        IHTMLAttributeCollection2_getNamedItem(Collection2, NameBstr, &Attribute);
        IHTMLAttributeCollection2_Release(Collection2);
    }
    SysFreeString(NameBstr);
    return Attribute;
}

static IHTMLDOMAttribute *ItemByName(IHTMLAttributeCollection *Collection, LPCWSTR Name)
{
    IDispatch *Dispatch = NULL;
    IHTMLDOMAttribute *Attribute = NULL;
    VARIANT Which;

    V_VT(&Which) = VT_BSTR;
    V_BSTR(&Which) = SysAllocString(Name);
    IHTMLAttributeCollection_item(Collection, &Which, &Dispatch);
    SysFreeString(V_BSTR(&Which));
    if (!Dispatch)
        return NULL;
    IDispatch_QueryInterface(Dispatch, &IID_IHTMLDOMAttribute, (VOID **)&Attribute);
    IDispatch_Release(Dispatch);
    ok(Attribute != NULL, "item(%ls) is not an IHTMLDOMAttribute\n", Name);
    return Attribute;
}

/* Name NULL: the named item does not exist */
static VOID CheckAttribute(IHTMLDOMAttribute *Attribute, LPCWSTR What, LPCWSTR Name, LPCWSTR Value, VARIANT_BOOL Specified, VARIANT_BOOL Expando)
{
    BSTR NodeName = NULL;
    VARIANT NodeValue;
    VARIANT_BOOL Flag = VARIANT_FALSE;
    IHTMLDOMAttribute2 *Attribute2 = NULL;
    HRESULT hr;

    if (!Name)
    {
        ok(Attribute == NULL, "%ls: found an item, expected none\n", What);
        return;
    }
    if (!Attribute)
        return;
    hr = IHTMLDOMAttribute_get_nodeName(Attribute, &NodeName);
    ok(hr == S_OK && NodeName && !wcscmp(NodeName, Name), "%ls: nodeName = %ls, expected %ls\n", What, NodeName ? NodeName : L"(null)", Name);
    SysFreeString(NodeName);
    VariantInit(&NodeValue);
    hr = IHTMLDOMAttribute_get_nodeValue(Attribute, &NodeValue);
    ok(hr == S_OK && V_VT(&NodeValue) == VT_BSTR && V_BSTR(&NodeValue) && !wcscmp(V_BSTR(&NodeValue), Value),
       "%ls: nodeValue vt %u, expected the string %ls\n", What, V_VT(&NodeValue), Value);
    VariantClear(&NodeValue);
    hr = IHTMLDOMAttribute_get_specified(Attribute, &Flag);
    ok(hr == S_OK && Flag == Specified, "%ls: specified = %d, expected %d\n", What, Flag, Specified);
    hr = IHTMLDOMAttribute_QueryInterface(Attribute, &IID_IHTMLDOMAttribute2, (VOID **)&Attribute2);
    ok(hr == S_OK && Attribute2 != NULL, "%ls: no IHTMLDOMAttribute2 (%08lx)\n", What, hr);
    Flag = VARIANT_FALSE;
    hr = Attribute2 ? IHTMLDOMAttribute2_get_expando(Attribute2, &Flag) : E_NOINTERFACE;
    ok(hr == S_OK && Flag == Expando, "%ls: expando = %d, expected %d\n", What, Flag, Expando);
    if (Attribute2)
        IHTMLDOMAttribute2_Release(Attribute2);
}

static VOID CheckNamed(IHTMLAttributeCollection *Collection, LPCWSTR What, LPCWSTR Name, LPCWSTR Value, VARIANT_BOOL Specified, VARIANT_BOOL Expando)
{
    IHTMLDOMAttribute *Attribute = NamedItem(Collection, Name);

    CheckAttribute(Attribute, What, Name, Value, Specified, Expando);
    if (Attribute)
        IHTMLDOMAttribute_Release(Attribute);
}

static VOID TestParsed(IHTMLDocument2 *Document)
{
    IHTMLAttributeCollection *Collection = Attributes(Document, L"span"), *Again;
    IHTMLDOMAttribute *Attribute;

    if (!Collection)
        return;
    CheckNamed(Collection, L"span id", L"id", L"s", VARIANT_TRUE, VARIANT_FALSE);
    CheckNamed(Collection, L"span title", L"title", L"t", VARIANT_TRUE, VARIANT_FALSE);
    CheckNamed(Collection, L"span foo", L"foo", L"bar", VARIANT_TRUE, VARIANT_TRUE);
    CheckNamed(Collection, L"span className", L"className", NULL, VARIANT_FALSE, VARIANT_FALSE);
    Attribute = ItemByName(Collection, L"id");
    CheckAttribute(Attribute, L"span item(id)", L"id", L"s", VARIANT_TRUE, VARIANT_FALSE);
    if (Attribute)
        IHTMLDOMAttribute_Release(Attribute);
    Again = Attributes(Document, L"span");
    ok(SameObject((IUnknown *)Again, (IUnknown *)Collection), "attributes is not the same object\n");
    if (Again)
        IHTMLAttributeCollection_Release(Again);
    IHTMLAttributeCollection_Release(Collection);
}

/* IHTMLElement6::getAttributeNode answers only attributes the element has (dom.c: a property attribute that is
 * not set gives NULL, where IHTMLElement4::getAttributeNode still gives a node with specified = FALSE) */
static VOID TestUnsetAttributeNode(IHTMLDocument2 *Document)
{
    IHTMLElement *Body = NULL;
    IHTMLElement6 *Element = NULL;
    IHTMLDOMAttribute2 *Attribute = NULL;
    BSTR Name;
    HRESULT hr;

    hr = IHTMLDocument2_get_body(Document, &Body);
    ok(hr == S_OK && Body != NULL, "get_body returned %08lx %p\n", hr, Body);
    if (!Body)
        return;
    hr = IHTMLElement_QueryInterface(Body, &IID_IHTMLElement6, (VOID **)&Element);
    ok(hr == S_OK, "QueryInterface(IID_IHTMLElement6) returned %08lx\n", hr);
    if (Element)
    {
        Name = SysAllocString(L"title");
        Attribute = (IHTMLDOMAttribute2 *)(ULONG_PTR)1;
        hr = IHTMLElement6_getAttributeNode(Element, Name, &Attribute);
        ok(hr == S_OK && Attribute == NULL,
           "getAttributeNode(title) of a body without a title returned %08lx %p, expected NULL\n", hr, Attribute);
        hr = IHTMLElement_put_title(Body, Name);
        ok(hr == S_OK, "put_title returned %08lx\n", hr);
        hr = IHTMLElement6_getAttributeNode(Element, Name, &Attribute);
        ok(hr == S_OK && Attribute != NULL, "getAttributeNode(title) after put_title returned %08lx %p, expected an attribute\n",
           hr, Attribute);
        if (Attribute)
            IHTMLDOMAttribute2_Release(Attribute);
        SysFreeString(Name);
        IHTMLElement6_Release(Element);
    }
    IHTMLElement_Release(Body);
}

START_TEST(HTMLAttributeCollection)
{
    IHTMLDocument2 *Document;

    OleInitialize(NULL);
    Document = LoadPage(Mode8Page);
    if (Document)
    {
        TestParsed(Document);
        IHTMLDocument2_Release(Document);
    }
    Document = LoadPage("<html><head></head><body><p>plain</p></body></html>");
    if (Document)
    {
        TestUnsetAttributeNode(Document);
        IHTMLDocument2_Release(Document);
    }
    OleUninitialize();
}
