#define STANDALONE
#include <apitest.h>

extern void func_HTMLDocumentEmbed(void);
extern void func_WebBrowserEmbed(void);

const struct test winetest_testlist[] =
{
    { "HTMLDocumentEmbed", func_HTMLDocumentEmbed },
    { "WebBrowserEmbed", func_WebBrowserEmbed },
    { 0, 0 }
};
