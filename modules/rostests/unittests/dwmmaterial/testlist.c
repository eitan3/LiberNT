#define STANDALONE
#include <apitest.h>

extern void func_BlurCapture(void);
extern void func_Damage(void);
extern void func_Material(void);
extern void func_Repair(void);

const struct test winetest_testlist[] =
{
    { "BlurCapture", func_BlurCapture },
    { "Damage", func_Damage },
    { "Material", func_Material },
    { "Repair", func_Repair },
    { 0, 0 }
};
