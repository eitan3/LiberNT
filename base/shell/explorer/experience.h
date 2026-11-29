/*
 * PROJECT:     LiberNT Explorer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Choose between the Classic and the Liber desktop experience
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#define LIBER_DESIGN_KEY        L"Software\\LiberNT\\Shell\\Design"
#define LIBER_EXPERIENCE_VALUE  L"Experience"
#define LIBER_EXPERIENCE_CLASSIC 0
#define LIBER_EXPERIENCE_LIBER   1
#define LIBER_ACCENT_FOLLOW      0xFFFFFFFF
#define LIBER_PLACEMENT_CORNER     0x0001
#define LIBER_PLACEMENT_RTL        0x0002
#define LIBER_PLACEMENT_TRAY_START 0x0004
#define LIBER_PLACEMENT_ALL        0x0007

DWORD LiberExperience_Get(VOID);
BOOL LiberExperience_IsLiber(VOID);
BOOL LiberExperience_IsDark(VOID);
DWORD LiberExperience_SurfaceTint(VOID);
BOOL LiberExperience_WidgetsEnabled(VOID);
DWORD LiberExperience_Accent(VOID);
DWORD LiberExperience_TaskbarStyle(VOID);
UINT LiberExperience_Placement(VOID);
VOID LiberExperience_SetDimShade(COLORREF shade);
VOID LiberExperience_SetGlassTint(double hue, double tint);
BOOL LiberExperience_UiFont(LPWSTR pszFamily, DWORD cchFamily);
