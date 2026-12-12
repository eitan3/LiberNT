#define STANDALONE
#include <apitest.h>

extern void func_DocumentActivateMe(void);
extern void func_BodyWindowEvents(void);
extern void func_CommentTag(void);
extern void func_ComputedStyle(void);
extern void func_EmptyDocument(void);
extern void func_ScriptMembers(void);
extern void func_ComputedStyleInfo(void);
extern void func_SvgTagName(void);
extern void func_WindowMembers(void);
extern void func_DocumentAggregation(void);
extern void func_DocumentBeforeUnload(void);
extern void func_DocumentBindCallback(void);
extern void func_DocumentCaller(void);
extern void func_DocumentCommands(void);
extern void func_DocumentEventsTail(void);
extern void func_DocumentContainerLock(void);
extern void func_DocumentCreate(void);
extern void func_DocumentControl(void);
extern void func_DocumentDispatchEx(void);
extern void func_DocumentInPlaceObject(void);
extern void func_DocumentNavigateUrl(void);
extern void func_DocumentOleObject(void);
extern void func_DocumentRefresh(void);
extern void func_DocumentSave(void);
extern void func_DocumentView(void);
extern void func_DocumentPersistMoniker(void);
extern void func_DocumentScriptState(void);
extern void func_DocumentInitNewEvents(void);
extern void func_DocumentLoadWake(void);
extern void func_DocumentMhtml(void);
extern void func_DocumentStreamRead(void);
extern void func_DocumentUnloaded(void);
extern void func_DocumentUnloadOrder(void);
extern void func_DocumentUnloadView(void);
extern void func_DocumentElements(void);
extern void func_DocumentExternal(void);
extern void func_DocumentFactoryNavigate(void);
extern void func_DocumentHandlers(void);
extern void func_DocumentIndirectEval(void);
extern void func_DocumentImageLoad(void);
extern void func_DocumentLoad(void);
extern void func_DocumentMembers(void);
extern void func_DocumentScript(void);
extern void func_DocumentScriptError(void);
extern void func_DocumentTimers(void);
extern void func_DocumentWindowExtras(void);
extern void func_DocumentXmlMime(void);
extern void func_DocumentWrite(void);
extern void func_HTMLAttributeCollection(void);
extern void func_HTMLStyleSheetImports(void);
extern void func_HTMLTableElement(void);
extern void func_HTMLDocumentControlHost(void);
extern void func_HTMLDocumentDom(void);
extern void func_HTMLDocumentEmbed(void);
extern void func_HTMLDocumentEvents(void);
extern void func_HTMLDocumentExternalObjects(void);
extern void func_HTMLDocumentInterfaces(void);
extern void func_HTMLDocumentReentry(void);
extern void func_WebBrowserEmbed(void);
extern void func_StorageEvent(void);
extern void func_TextareaInForm(void);
extern void func_XMLHttpRequestSync(void);

const struct test winetest_testlist[] =
{
    { "DocumentActivateMe", func_DocumentActivateMe },
    { "BodyWindowEvents", func_BodyWindowEvents },
    { "CommentTag", func_CommentTag },
    { "ComputedStyle", func_ComputedStyle },
    { "EmptyDocument", func_EmptyDocument },
    { "ScriptMembers", func_ScriptMembers },
    { "ComputedStyleInfo", func_ComputedStyleInfo },
    { "SvgTagName", func_SvgTagName },
    { "WindowMembers", func_WindowMembers },
    { "DocumentAggregation", func_DocumentAggregation },
    { "DocumentBeforeUnload", func_DocumentBeforeUnload },
    { "DocumentBindCallback", func_DocumentBindCallback },
    { "DocumentCaller", func_DocumentCaller },
    { "DocumentCommands", func_DocumentCommands },
    { "DocumentEventsTail", func_DocumentEventsTail },
    { "DocumentContainerLock", func_DocumentContainerLock },
    { "DocumentCreate", func_DocumentCreate },
    { "DocumentControl", func_DocumentControl },
    { "DocumentDispatchEx", func_DocumentDispatchEx },
    { "DocumentInPlaceObject", func_DocumentInPlaceObject },
    { "DocumentNavigateUrl", func_DocumentNavigateUrl },
    { "DocumentOleObject", func_DocumentOleObject },
    { "DocumentRefresh", func_DocumentRefresh },
    { "DocumentSave", func_DocumentSave },
    { "DocumentView", func_DocumentView },
    { "DocumentPersistMoniker", func_DocumentPersistMoniker },
    { "DocumentScriptState", func_DocumentScriptState },
    { "DocumentInitNewEvents", func_DocumentInitNewEvents },
    { "DocumentLoadWake", func_DocumentLoadWake },
    { "DocumentMhtml", func_DocumentMhtml },
    { "DocumentStreamRead", func_DocumentStreamRead },
    { "DocumentUnloaded", func_DocumentUnloaded },
    { "DocumentUnloadOrder", func_DocumentUnloadOrder },
    { "DocumentUnloadView", func_DocumentUnloadView },
    { "DocumentElements", func_DocumentElements },
    { "DocumentExternal", func_DocumentExternal },
    { "DocumentFactoryNavigate", func_DocumentFactoryNavigate },
    { "DocumentHandlers", func_DocumentHandlers },
    { "DocumentIndirectEval", func_DocumentIndirectEval },
    { "DocumentImageLoad", func_DocumentImageLoad },
    { "DocumentLoad", func_DocumentLoad },
    { "DocumentMembers", func_DocumentMembers },
    { "DocumentScript", func_DocumentScript },
    { "DocumentScriptError", func_DocumentScriptError },
    { "DocumentTimers", func_DocumentTimers },
    { "DocumentWindowExtras", func_DocumentWindowExtras },
    { "DocumentXmlMime", func_DocumentXmlMime },
    { "DocumentWrite", func_DocumentWrite },
    { "HTMLAttributeCollection", func_HTMLAttributeCollection },
    { "HTMLStyleSheetImports", func_HTMLStyleSheetImports },
    { "HTMLTableElement", func_HTMLTableElement },
    { "HTMLDocumentControlHost", func_HTMLDocumentControlHost },
    { "HTMLDocumentDom", func_HTMLDocumentDom },
    { "HTMLDocumentEmbed", func_HTMLDocumentEmbed },
    { "HTMLDocumentEvents", func_HTMLDocumentEvents },
    { "HTMLDocumentExternalObjects", func_HTMLDocumentExternalObjects },
    { "HTMLDocumentInterfaces", func_HTMLDocumentInterfaces },
    { "HTMLDocumentReentry", func_HTMLDocumentReentry },
    { "WebBrowserEmbed", func_WebBrowserEmbed },
    { "StorageEvent", func_StorageEvent },
    { "TextareaInForm", func_TextareaInForm },
    { "XMLHttpRequestSync", func_XMLHttpRequestSync },
    { 0, 0 }
};
