/*
 * PROJECT:     LiberNT Settings
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Staged Liber desktop design values and what applying them notifies
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#define LIBER_DESIGN_KEY L"Software\\LiberNT\\Shell\\Design"

#define LIBER_DESIGN_ACCENT_PRESETS 10
#define LIBER_DESIGN_ACCENT_FOLLOW  0xFFFFFFFF

#define LIBER_DESIGN_START_COLUMNS_MIN     4
#define LIBER_DESIGN_START_COLUMNS_MAX     8
#define LIBER_DESIGN_START_COLUMNS_DEFAULT 6
#define LIBER_DESIGN_START_ROWS_MIN        2
#define LIBER_DESIGN_START_ROWS_MAX        5
#define LIBER_DESIGN_START_ROWS_DEFAULT    3
#define LIBER_DESIGN_START_LIBER           0
#define LIBER_DESIGN_START_CLASSIC         1

#define LIBER_DESIGN_CHANGE_EXPERIENCE  0x0001
#define LIBER_DESIGN_CHANGE_TINT        0x0002
#define LIBER_DESIGN_CHANGE_ACCENT      0x0004
#define LIBER_DESIGN_CHANGE_TASKBAR     0x0008
#define LIBER_DESIGN_CHANGE_ALIGNMENT   0x0010
#define LIBER_DESIGN_CHANGE_DIM         0x0020
#define LIBER_DESIGN_CHANGE_WIDGETS     0x0040
#define LIBER_DESIGN_CHANGE_FONT        0x0080
#define LIBER_DESIGN_CHANGE_DIRECTION   0x0100
#define LIBER_DESIGN_CHANGE_TRAY        0x0200
#define LIBER_DESIGN_CHANGE_START_COLUMNS 0x0400
#define LIBER_DESIGN_CHANGE_START_ROWS  0x0800
#define LIBER_DESIGN_CHANGE_START_STYLE 0x1000
#define LIBER_DESIGN_CHANGE_ALL         0x1FFF

#define LIBER_DESIGN_NOTIFY_EXPERIENCE  0x0001
#define LIBER_DESIGN_NOTIFY_COLORS      0x0002
#define LIBER_DESIGN_NOTIFY_TASKBAR     0x0004
#define LIBER_DESIGN_NOTIFY_WIDGETS     0x0008
#define LIBER_DESIGN_NOTIFY_COMPOSITOR  0x0010
#define LIBER_DESIGN_NOTIFY_START       0x0020

typedef struct _LIBER_DESIGN
{
    DWORD Experience;
    DWORD SurfaceTint;
    DWORD Accent;
    DWORD TaskbarStyle;
    DWORD TaskbarAlignment;
    DWORD WallpaperDim;
    DWORD Widgets;
    DWORD Direction;
    DWORD TrayPosition;
    DWORD StartColumns;
    DWORD StartRows;
    DWORD StartStyle;
    WCHAR UiFont[LF_FACESIZE];
} LIBER_DESIGN;

VOID LiberDesign_Load(HKEY hKey, LIBER_DESIGN *pDesign);
LONG LiberDesign_Store(HKEY hKey, const LIBER_DESIGN *pDesign, UINT changes);
UINT LiberDesign_Changes(const LIBER_DESIGN *pStored, const LIBER_DESIGN *pPending);
UINT LiberDesign_Notifications(UINT changes);
VOID LiberDesign_Rebase(const LIBER_DESIGN *pBase, const LIBER_DESIGN *pStored, LIBER_DESIGN *pPending);
