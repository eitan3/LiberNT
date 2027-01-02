#define STANDALONE
#include <apitest.h>

extern void func_NcIsValidConnectionName(void);
extern void func_TrayStatusThread(void);

const struct test winetest_testlist[] =
{
    { "NcIsValidConnectionName", func_NcIsValidConnectionName },
    { "TrayStatusThread", func_TrayStatusThread },
    { 0, 0 }
};
