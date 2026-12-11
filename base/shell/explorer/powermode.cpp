/*
 * PROJECT:     LiberNT Explorer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Power mode overlays on the Balanced plan, shared by the power flyouts
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 */

#include <windows.h>

#include "powermode.h"

HMODULE g_hPowrProf = NULL;
PFN_POWERGETACTIVESCHEME g_pfnPowerGetActiveScheme = NULL;
PFN_POWERSETACTIVESCHEME g_pfnPowerSetActiveScheme = NULL;
PFN_POWERGETACTUALOVERLAYSCHEME g_pfnPowerGetActualOverlayScheme = NULL;
PFN_POWERSETACTIVEOVERLAYSCHEME g_pfnPowerSetActiveOverlayScheme = NULL;

static const GUID g_TfyBalancedScheme = { 0x381B4222, 0xF694, 0x41F0, { 0x96, 0x85, 0xFF, 0x5B, 0xB2, 0x60, 0xDF, 0x2E } };

/* The power mode is an overlay on the Balanced plan */
const TFYPOWERMODE g_TfyPowerModes[TFY_POWER_MODES] =
{
    { { 0x961CC777, 0x2547, 0x4F9D, { 0x81, 0x74, 0x7D, 0x86, 0x18, 0x1B, 0x8A, 0x7A } }, L"Best power efficiency" },
    { { 0x00000000, 0x0000, 0x0000, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } }, L"Balanced" },
    { { 0xDED574B5, 0x45A0, 0x4F42, { 0x87, 0x37, 0x46, 0x34, 0x5C, 0x09, 0xC2, 0x38 } }, L"Best performance" }
};

BOOL TfyLoadPowrProf()
{
    if (g_hPowrProf)
        return g_pfnPowerGetActiveScheme && g_pfnPowerSetActiveScheme &&
               g_pfnPowerGetActualOverlayScheme && g_pfnPowerSetActiveOverlayScheme;
    g_hPowrProf = LoadLibraryW(L"powrprof.dll");
    if (!g_hPowrProf)
        return FALSE;
    g_pfnPowerGetActiveScheme = (PFN_POWERGETACTIVESCHEME)GetProcAddress(g_hPowrProf, "PowerGetActiveScheme");
    g_pfnPowerSetActiveScheme = (PFN_POWERSETACTIVESCHEME)GetProcAddress(g_hPowrProf, "PowerSetActiveScheme");
    g_pfnPowerGetActualOverlayScheme = (PFN_POWERGETACTUALOVERLAYSCHEME)GetProcAddress(g_hPowrProf, "PowerGetActualOverlayScheme");
    g_pfnPowerSetActiveOverlayScheme = (PFN_POWERSETACTIVEOVERLAYSCHEME)GetProcAddress(g_hPowrProf, "PowerSetActiveOverlayScheme");
    return g_pfnPowerGetActiveScheme && g_pfnPowerSetActiveScheme &&
           g_pfnPowerGetActualOverlayScheme && g_pfnPowerSetActiveOverlayScheme;
}

BOOL
TfyBalancedActive(VOID)
{
    GUID *pScheme = NULL;
    BOOL bBalanced;

    if (g_pfnPowerGetActiveScheme(NULL, &pScheme) != ERROR_SUCCESS || !pScheme)
        return FALSE;
    bBalanced = IsEqualGUID(*pScheme, g_TfyBalancedScheme);
    LocalFree(pScheme);
    return bBalanced;
}

int
TfyActivePowerMode(VOID)
{
    GUID Overlay;

    if (!TfyLoadPowrProf() || !TfyBalancedActive() || g_pfnPowerGetActualOverlayScheme(&Overlay) != ERROR_SUCCESS)
        return -1;
    for (int i = 0; i < (int)_countof(g_TfyPowerModes); i++)
    {
        if (IsEqualGUID(Overlay, g_TfyPowerModes[i].Overlay))
            return i;
    }
    return -1;
}

/* Outside the Balanced plan there is no overlay: stepping starts from Balanced itself */
int
TfyNextPowerMode(int iMode)
{
    if (iMode < 0)
        iMode = 1;
    return (iMode + 1) % TFY_POWER_MODES;
}

BOOL
TfySetPowerMode(int iMode)
{
    if (!TfyLoadPowrProf())
        return FALSE;
    if (!TfyBalancedActive() && g_pfnPowerSetActiveScheme(NULL, &g_TfyBalancedScheme) != ERROR_SUCCESS)
        return FALSE;
    return g_pfnPowerSetActiveOverlayScheme(g_TfyPowerModes[iMode].Overlay) == ERROR_SUCCESS;
}
