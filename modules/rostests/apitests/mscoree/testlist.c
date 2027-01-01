#define STANDALONE
#include <apitest.h>

extern void func_Contracts(void);
extern void func_CorBindToRuntimeEx(void);
extern void func_LegacyBinding(void);
extern void func_Mono(void);
extern void func_RequestedRuntime(void);
extern void func_Runtime(void);

const struct test winetest_testlist[] =
{
    { "Contracts", func_Contracts },
    { "CorBindToRuntimeEx", func_CorBindToRuntimeEx },
    { "LegacyBinding", func_LegacyBinding },
    { "Mono", func_Mono },
    { "RequestedRuntime", func_RequestedRuntime },
    { "Runtime", func_Runtime },
    { 0, 0 }
};
