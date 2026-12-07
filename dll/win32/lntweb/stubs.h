/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Default E_NOTIMPL members of the HTML document, window and element interfaces
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

namespace lntweb
{

class StubIHTMLDocument2 : public IHTMLDocument2
{
public:
    STDMETHODIMP get_Script(IDispatch **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_all(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_body(IHTMLElement **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_activeElement(IHTMLElement **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_images(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_applets(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_links(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_forms(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_anchors(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_title(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_title(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_scripts(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_designMode(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_designMode(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_selection(IHTMLSelectionObject **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_readyState(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_frames(IHTMLFramesCollection2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_embeds(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_plugins(IHTMLElementCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_alinkColor(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_alinkColor(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_bgColor(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_bgColor(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_fgColor(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_fgColor(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_linkColor(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_linkColor(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_vlinkColor(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_vlinkColor(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_referrer(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_location(IHTMLLocation **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_lastModified(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_URL(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_URL(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_domain(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_domain(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_cookie(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_cookie(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_expando(VARIANT_BOOL v) override { return E_NOTIMPL; }
    STDMETHODIMP get_expando(VARIANT_BOOL *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_charset(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_charset(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_defaultCharset(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_defaultCharset(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_mimeType(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_fileSize(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_fileCreatedDate(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_fileModifiedDate(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_fileUpdatedDate(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_security(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_protocol(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_nameProp(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP write(SAFEARRAY *psarray) override { return E_NOTIMPL; }
    STDMETHODIMP writeln(SAFEARRAY *psarray) override { return E_NOTIMPL; }
    STDMETHODIMP open(BSTR url, VARIANT name, VARIANT features, VARIANT replace, IDispatch **pomWindowResult) override { return E_NOTIMPL; }
    STDMETHODIMP close() override { return E_NOTIMPL; }
    STDMETHODIMP clear() override { return E_NOTIMPL; }
    STDMETHODIMP queryCommandSupported(BSTR cmdID, VARIANT_BOOL *pfRet) override { return E_NOTIMPL; }
    STDMETHODIMP queryCommandEnabled(BSTR cmdID, VARIANT_BOOL *pfRet) override { return E_NOTIMPL; }
    STDMETHODIMP queryCommandState(BSTR cmdID, VARIANT_BOOL *pfRet) override { return E_NOTIMPL; }
    STDMETHODIMP queryCommandIndeterm(BSTR cmdID, VARIANT_BOOL *pfRet) override { return E_NOTIMPL; }
    STDMETHODIMP queryCommandText(BSTR cmdID, BSTR *pcmdText) override { return E_NOTIMPL; }
    STDMETHODIMP queryCommandValue(BSTR cmdID, VARIANT *pcmdValue) override { return E_NOTIMPL; }
    STDMETHODIMP execCommand(BSTR cmdID, VARIANT_BOOL showUI, VARIANT value, VARIANT_BOOL *pfRet) override { return E_NOTIMPL; }
    STDMETHODIMP execCommandShowHelp(BSTR cmdID, VARIANT_BOOL *pfRet) override { return E_NOTIMPL; }
    STDMETHODIMP createElement(BSTR eTag, IHTMLElement **newElem) override { return E_NOTIMPL; }
    STDMETHODIMP put_onhelp(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onhelp(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onclick(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onclick(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondblclick(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondblclick(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onkeyup(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onkeyup(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onkeydown(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onkeydown(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onkeypress(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onkeypress(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmouseup(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmouseup(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmousedown(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmousedown(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmousemove(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmousemove(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmouseout(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmouseout(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmouseover(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmouseover(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onreadystatechange(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onreadystatechange(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onafterupdate(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onafterupdate(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onrowexit(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onrowexit(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onrowenter(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onrowenter(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondragstart(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondragstart(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onselectstart(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onselectstart(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP elementFromPoint(LONG x, LONG y, IHTMLElement **elementHit) override { return E_NOTIMPL; }
    STDMETHODIMP get_parentWindow(IHTMLWindow2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_styleSheets(IHTMLStyleSheetsCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onbeforeupdate(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onbeforeupdate(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onerrorupdate(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onerrorupdate(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP toString(BSTR *String) override { return E_NOTIMPL; }
    STDMETHODIMP createStyleSheet(BSTR bstrHref, LONG lIndex, IHTMLStyleSheet **ppnewStyleSheet) override { return E_NOTIMPL; }
};

class StubIHTMLDocument3 : public IHTMLDocument3
{
public:
    STDMETHODIMP releaseCapture() override { return E_NOTIMPL; }
    STDMETHODIMP recalc(VARIANT_BOOL fForce = 0) override { return E_NOTIMPL; }
    STDMETHODIMP createTextNode(BSTR text, IHTMLDOMNode **newTextNode) override { return E_NOTIMPL; }
    STDMETHODIMP get_documentElement(IHTMLElement **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_uniqueID(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP attachEvent(BSTR event, IDispatch *pDisp, VARIANT_BOOL *pfResult) override { return E_NOTIMPL; }
    STDMETHODIMP detachEvent(BSTR event, IDispatch *pDisp) override { return E_NOTIMPL; }
    STDMETHODIMP put_onrowsdelete(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onrowsdelete(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onrowsinserted(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onrowsinserted(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_oncellchange(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_oncellchange(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondatasetchanged(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondatasetchanged(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondataavailable(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondataavailable(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondatasetcomplete(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondatasetcomplete(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onpropertychange(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onpropertychange(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_dir(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_dir(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_oncontextmenu(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_oncontextmenu(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onstop(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onstop(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP createDocumentFragment(IHTMLDocument2 **pNewDoc) override { return E_NOTIMPL; }
    STDMETHODIMP get_parentDocument(IHTMLDocument2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_enableDownload(VARIANT_BOOL v) override { return E_NOTIMPL; }
    STDMETHODIMP get_enableDownload(VARIANT_BOOL *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_baseUrl(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_baseUrl(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_childNodes(IDispatch **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_inheritStyleSheets(VARIANT_BOOL v) override { return E_NOTIMPL; }
    STDMETHODIMP get_inheritStyleSheets(VARIANT_BOOL *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onbeforeeditfocus(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onbeforeeditfocus(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP getElementsByName(BSTR v, IHTMLElementCollection **pelColl) override { return E_NOTIMPL; }
    STDMETHODIMP getElementById(BSTR v, IHTMLElement **pel) override { return E_NOTIMPL; }
    STDMETHODIMP getElementsByTagName(BSTR v, IHTMLElementCollection **pelColl) override { return E_NOTIMPL; }
};

class StubIHTMLWindow2 : public IHTMLWindow2
{
public:
    STDMETHODIMP item(VARIANT *pvarIndex, VARIANT *pvarResult) override { return E_NOTIMPL; }
    STDMETHODIMP get_length(LONG *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_frames(IHTMLFramesCollection2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_defaultStatus(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_defaultStatus(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_status(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_status(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP setTimeout(BSTR expression, LONG msec, VARIANT *language, LONG *timerID) override { return E_NOTIMPL; }
    STDMETHODIMP clearTimeout(LONG timerID) override { return E_NOTIMPL; }
    STDMETHODIMP alert(BSTR message = (BSTR)L"") override { return E_NOTIMPL; }
    STDMETHODIMP confirm(BSTR message, VARIANT_BOOL *confirmed) override { return E_NOTIMPL; }
    STDMETHODIMP prompt(BSTR message, BSTR defstr, VARIANT *textdata) override { return E_NOTIMPL; }
    STDMETHODIMP get_Image(IHTMLImageElementFactory **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_location(IHTMLLocation **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_history(IOmHistory **p) override { return E_NOTIMPL; }
    STDMETHODIMP close() override { return E_NOTIMPL; }
    STDMETHODIMP put_opener(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_opener(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_navigator(IOmNavigator **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_name(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_name(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_parent(IHTMLWindow2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP open(BSTR url, BSTR name, BSTR features, VARIANT_BOOL replace, IHTMLWindow2 **pomWindowResult) override { return E_NOTIMPL; }
    STDMETHODIMP get_self(IHTMLWindow2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_top(IHTMLWindow2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_window(IHTMLWindow2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP navigate(BSTR url) override { return E_NOTIMPL; }
    STDMETHODIMP put_onfocus(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onfocus(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onblur(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onblur(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onload(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onload(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onbeforeunload(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onbeforeunload(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onunload(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onunload(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onhelp(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onhelp(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onerror(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onerror(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onresize(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onresize(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onscroll(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onscroll(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_document(IHTMLDocument2 **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_event(IHTMLEventObj **p) override { return E_NOTIMPL; }
    STDMETHODIMP get__newEnum(IUnknown **p) override { return E_NOTIMPL; }
    STDMETHODIMP showModalDialog(BSTR dialog, VARIANT *varArgIn, VARIANT *varOptions, VARIANT *varArgOut) override { return E_NOTIMPL; }
    STDMETHODIMP showHelp(BSTR helpURL, VARIANT helpArg, BSTR features = (BSTR)L"") override { return E_NOTIMPL; }
    STDMETHODIMP get_screen(IHTMLScreen **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_Option(IHTMLOptionElementFactory **p) override { return E_NOTIMPL; }
    STDMETHODIMP focus() override { return E_NOTIMPL; }
    STDMETHODIMP get_closed(VARIANT_BOOL *p) override { return E_NOTIMPL; }
    STDMETHODIMP blur() override { return E_NOTIMPL; }
    STDMETHODIMP scroll(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP get_clientInformation(IOmNavigator **p) override { return E_NOTIMPL; }
    STDMETHODIMP setInterval(BSTR expression, LONG msec, VARIANT *language, LONG *timerID) override { return E_NOTIMPL; }
    STDMETHODIMP clearInterval(LONG timerID) override { return E_NOTIMPL; }
    STDMETHODIMP put_offscreenBuffering(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_offscreenBuffering(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP execScript(BSTR scode, BSTR language, VARIANT *pvarRet) override { return E_NOTIMPL; }
    STDMETHODIMP toString(BSTR *String) override { return E_NOTIMPL; }
    STDMETHODIMP scrollBy(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP scrollTo(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP moveTo(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP moveBy(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP resizeTo(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP resizeBy(LONG x, LONG y) override { return E_NOTIMPL; }
    STDMETHODIMP get_external(IDispatch **p) override { return E_NOTIMPL; }
};

class StubIHTMLElement : public IHTMLElement
{
public:
    STDMETHODIMP setAttribute(BSTR strAttributeName, VARIANT AttributeValue, LONG lFlags = 1) override { return E_NOTIMPL; }
    STDMETHODIMP getAttribute(BSTR strAttributeName, LONG lFlags, VARIANT *AttributeValue) override { return E_NOTIMPL; }
    STDMETHODIMP removeAttribute(BSTR strAttributeName, LONG lFlags, VARIANT_BOOL *pfSuccess) override { return E_NOTIMPL; }
    STDMETHODIMP put_className(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_className(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_id(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_id(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_tagName(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_parentElement(IHTMLElement **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_style(IHTMLStyle **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onhelp(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onhelp(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onclick(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onclick(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondblclick(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondblclick(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onkeydown(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onkeydown(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onkeyup(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onkeyup(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onkeypress(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onkeypress(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmouseout(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmouseout(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmouseover(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmouseover(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmousemove(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmousemove(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmousedown(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmousedown(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onmouseup(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onmouseup(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_document(IDispatch **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_title(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_title(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_language(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_language(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onselectstart(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onselectstart(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP scrollIntoView(VARIANT varargStart) override { return E_NOTIMPL; }
    STDMETHODIMP contains(IHTMLElement *pChild, VARIANT_BOOL *pfResult) override { return E_NOTIMPL; }
    STDMETHODIMP get_sourceIndex(LONG *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_recordNumber(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_lang(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_lang(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_offsetLeft(LONG *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_offsetTop(LONG *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_offsetWidth(LONG *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_offsetHeight(LONG *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_offsetParent(IHTMLElement **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_innerHTML(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_innerHTML(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_innerText(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_innerText(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_outerHTML(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_outerHTML(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_outerText(BSTR v) override { return E_NOTIMPL; }
    STDMETHODIMP get_outerText(BSTR *p) override { return E_NOTIMPL; }
    STDMETHODIMP insertAdjacentHTML(BSTR where, BSTR html) override { return E_NOTIMPL; }
    STDMETHODIMP insertAdjacentText(BSTR where, BSTR text) override { return E_NOTIMPL; }
    STDMETHODIMP get_parentTextEdit(IHTMLElement **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_isTextEdit(VARIANT_BOOL *p) override { return E_NOTIMPL; }
    STDMETHODIMP click() override { return E_NOTIMPL; }
    STDMETHODIMP get_filters(IHTMLFiltersCollection **p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondragstart(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondragstart(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP toString(BSTR *String) override { return E_NOTIMPL; }
    STDMETHODIMP put_onbeforeupdate(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onbeforeupdate(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onafterupdate(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onafterupdate(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onerrorupdate(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onerrorupdate(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onrowexit(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onrowexit(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onrowenter(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onrowenter(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondatasetchanged(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondatasetchanged(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondataavailable(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondataavailable(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_ondatasetcomplete(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_ondatasetcomplete(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP put_onfilterchange(VARIANT v) override { return E_NOTIMPL; }
    STDMETHODIMP get_onfilterchange(VARIANT *p) override { return E_NOTIMPL; }
    STDMETHODIMP get_children(IDispatch **p) override { return E_NOTIMPL; }
    STDMETHODIMP get_all(IDispatch **p) override { return E_NOTIMPL; }
};

}
