/*
 * PROJECT:     LiberNT Explorer - Unit-tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Pin the power modes shared by the power flyouts to the Windows power schemes
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#include <windows.h>
#include <initguid.h>

#include "powermode.h"

DEFINE_GUID(TEST_GUID_BEST_POWER_EFFICIENCY, 0x961CC777, 0x2547, 0x4F9D, 0x81, 0x74, 0x7D, 0x86, 0x18, 0x1B, 0x8A, 0x7A);
DEFINE_GUID(TEST_GUID_BEST_PERFORMANCE, 0xDED574B5, 0x45A0, 0x4F42, 0x87, 0x37, 0x46, 0x34, 0x5C, 0x09, 0xC2, 0x38);

START_TEST(Power)
{
    int mode;

    ok(IsEqualGUID(g_TfyPowerModes[0].Overlay, TEST_GUID_BEST_POWER_EFFICIENCY), "mode 0 is the best power efficiency overlay\n");
    ok(IsEqualGUID(g_TfyPowerModes[1].Overlay, GUID_NULL), "mode 1 is Balanced without an overlay\n");
    ok(IsEqualGUID(g_TfyPowerModes[2].Overlay, TEST_GUID_BEST_PERFORMANCE), "mode 2 is the best performance overlay\n");
    ok(!wcscmp(g_TfyPowerModes[1].pszName, L"Balanced"), "name %ls\n", g_TfyPowerModes[1].pszName);

    ok(TfyNextPowerMode(0) == 1 && TfyNextPowerMode(1) == 2 && TfyNextPowerMode(2) == 0, "the modes step in a cycle\n");
    ok(TfyNextPowerMode(-1) == 2, "off the Balanced plan the first mode is the one after Balanced: %d\n",
       TfyNextPowerMode(-1));

    if (!TfyLoadPowrProf())
    {
        skip("powrprof.dll has no power mode overlay functions\n");
        return;
    }
    ok(TfyLoadPowrProf(), "loading twice\n");

    mode = TfyActivePowerMode();
    ok(mode >= -1 && mode < TFY_POWER_MODES, "mode %d\n", mode);
    if (!TfyBalancedActive())
        ok(mode == -1, "mode %d outside the Balanced plan\n", mode);
}
