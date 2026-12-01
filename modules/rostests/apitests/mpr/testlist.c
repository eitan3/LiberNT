/*
 * PROJECT:     LiberNT mpr.dll API Tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test list
 */

#define STANDALONE
#include <apitest.h>

extern void func_WNetConnection(void);
extern void func_WNetDialog(void);
extern void func_WNetEnum(void);
extern void func_WNetFormatNetworkName(void);

const struct test winetest_testlist[] =
{
    { "WNetConnection", func_WNetConnection },
    { "WNetDialog", func_WNetDialog },
    { "WNetEnum", func_WNetEnum },
    { "WNetFormatNetworkName", func_WNetFormatNetworkName },

    { 0, 0 }
};
