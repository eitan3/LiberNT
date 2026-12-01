#define STANDALONE
#include <apitest.h>

extern void func_BlurCapture(void);
extern void func_Material(void);

const struct test winetest_testlist[] =
{
    { "BlurCapture", func_BlurCapture },
    { "Material", func_Material },
    { 0, 0 }
};
