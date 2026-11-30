/*
 * PROJECT:     LiberNT Settings
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Staged Liber desktop design values and what applying them notifies
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <windows.h>
#include <assert.h>

#include "liberdesign.h"

static DWORD
ReadValue(HKEY hKey, LPCWSTR value, DWORD fallback)
{
    DWORD data = 0, size = sizeof(data);

    if (!hKey || RegGetValueW(hKey, NULL, value, RRF_RT_REG_DWORD, NULL, &data, &size) != ERROR_SUCCESS)
        return fallback;
    return data;
}

static DWORD
ReadRange(HKEY hKey, LPCWSTR value, DWORD minimum, DWORD maximum, DWORD fallback)
{
    DWORD data = ReadValue(hKey, value, fallback);

    assert(minimum <= fallback && fallback <= maximum);
    return data >= minimum && data <= maximum ? data : fallback;
}

VOID
LiberDesign_Load(HKEY hKey, LIBER_DESIGN *pDesign)
{
    DWORD size = sizeof(pDesign->UiFont);
    DWORD accent;

    assert(pDesign);
    ZeroMemory(pDesign, sizeof(*pDesign));
    pDesign->Experience = ReadValue(hKey, L"Experience", 0) == 1 ? 1 : 0;
    pDesign->SurfaceTint = ReadValue(hKey, L"SurfaceTint", 2);
    if (pDesign->SurfaceTint > 2)
        pDesign->SurfaceTint = 2;
    accent = ReadValue(hKey, L"Accent", LIBER_DESIGN_ACCENT_FOLLOW);
    pDesign->Accent = accent < LIBER_DESIGN_ACCENT_PRESETS ? accent : LIBER_DESIGN_ACCENT_FOLLOW;
    pDesign->TaskbarStyle = ReadValue(hKey, L"TaskbarStyle", 2);
    if (pDesign->TaskbarStyle > 2)
        pDesign->TaskbarStyle = 2;
    pDesign->TaskbarAlignment = ReadValue(hKey, L"TaskbarAlignment", 1) == 0 ? 0 : 1;
    pDesign->WallpaperDim = ReadValue(hKey, L"WallpaperDim", 0) == 1 ? 1 : 0;
    pDesign->Widgets = ReadValue(hKey, L"Widgets", 1) != 0 ? 1 : 0;
    pDesign->Direction = ReadValue(hKey, L"Direction", 0) == 1 ? 1 : 0;
    pDesign->TrayPosition = ReadValue(hKey, L"TrayPosition", 0) == 1 ? 1 : 0;
    pDesign->StartColumns = ReadRange(hKey, L"StartColumns", LIBER_DESIGN_START_COLUMNS_MIN,
                                      LIBER_DESIGN_START_COLUMNS_MAX, LIBER_DESIGN_START_COLUMNS_DEFAULT);
    pDesign->StartRows = ReadRange(hKey, L"StartRows", LIBER_DESIGN_START_ROWS_MIN, LIBER_DESIGN_START_ROWS_MAX,
                                   LIBER_DESIGN_START_ROWS_DEFAULT);
    pDesign->StartStyle = ReadValue(hKey, L"StartStyle", LIBER_DESIGN_START_CLASSIC) == LIBER_DESIGN_START_LIBER
                              ? LIBER_DESIGN_START_LIBER
                              : LIBER_DESIGN_START_CLASSIC;
    if (!hKey || RegGetValueW(hKey, NULL, L"UiFont", RRF_RT_REG_SZ, NULL, pDesign->UiFont, &size) != ERROR_SUCCESS)
        pDesign->UiFont[0] = UNICODE_NULL;
    pDesign->UiFont[LF_FACESIZE - 1] = UNICODE_NULL;
}

static LONG
StoreValue(HKEY hKey, LPCWSTR value, DWORD data)
{
    return RegSetValueExW(hKey, value, 0, REG_DWORD, (const BYTE *)&data, sizeof(data));
}

LONG
LiberDesign_Store(HKEY hKey, const LIBER_DESIGN *pDesign, UINT changes)
{
    LONG error = ERROR_SUCCESS;

    assert(hKey && pDesign);
    assert((changes & ~LIBER_DESIGN_CHANGE_ALL) == 0);
    assert(pDesign->Experience <= 1 && pDesign->SurfaceTint <= 2 && pDesign->TaskbarStyle <= 2);
    assert(pDesign->Accent < LIBER_DESIGN_ACCENT_PRESETS || pDesign->Accent == LIBER_DESIGN_ACCENT_FOLLOW);
    assert(pDesign->TaskbarAlignment <= 1 && pDesign->WallpaperDim <= 1 && pDesign->Widgets <= 1);
    assert(pDesign->Direction <= 1 && pDesign->TrayPosition <= 1);
    assert(pDesign->StartColumns >= LIBER_DESIGN_START_COLUMNS_MIN &&
           pDesign->StartColumns <= LIBER_DESIGN_START_COLUMNS_MAX);
    assert(pDesign->StartRows >= LIBER_DESIGN_START_ROWS_MIN && pDesign->StartRows <= LIBER_DESIGN_START_ROWS_MAX);
    assert(pDesign->StartStyle <= LIBER_DESIGN_START_CLASSIC);
    if (changes & LIBER_DESIGN_CHANGE_EXPERIENCE)
        error = StoreValue(hKey, L"Experience", pDesign->Experience);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_TINT))
        error = StoreValue(hKey, L"SurfaceTint", pDesign->SurfaceTint);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_ACCENT))
        error = StoreValue(hKey, L"Accent", pDesign->Accent);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_TASKBAR))
        error = StoreValue(hKey, L"TaskbarStyle", pDesign->TaskbarStyle);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_ALIGNMENT))
        error = StoreValue(hKey, L"TaskbarAlignment", pDesign->TaskbarAlignment);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_DIM))
        error = StoreValue(hKey, L"WallpaperDim", pDesign->WallpaperDim);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_WIDGETS))
        error = StoreValue(hKey, L"Widgets", pDesign->Widgets);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_DIRECTION))
        error = StoreValue(hKey, L"Direction", pDesign->Direction);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_TRAY))
        error = StoreValue(hKey, L"TrayPosition", pDesign->TrayPosition);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_START_COLUMNS))
        error = StoreValue(hKey, L"StartColumns", pDesign->StartColumns);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_START_ROWS))
        error = StoreValue(hKey, L"StartRows", pDesign->StartRows);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_START_STYLE))
        error = StoreValue(hKey, L"StartStyle", pDesign->StartStyle);
    if (error == ERROR_SUCCESS && (changes & LIBER_DESIGN_CHANGE_FONT))
    {
        error = RegSetValueExW(hKey, L"UiFont", 0, REG_SZ, (const BYTE *)pDesign->UiFont,
                               (DWORD)((wcslen(pDesign->UiFont) + 1) * sizeof(WCHAR)));
    }
    return error;
}

UINT
LiberDesign_Changes(const LIBER_DESIGN *pStored, const LIBER_DESIGN *pPending)
{
    UINT changes = 0;

    assert(pStored && pPending);
    if (pStored->Experience != pPending->Experience)
        changes |= LIBER_DESIGN_CHANGE_EXPERIENCE;
    if (pStored->SurfaceTint != pPending->SurfaceTint)
        changes |= LIBER_DESIGN_CHANGE_TINT;
    if (pStored->Accent != pPending->Accent)
        changes |= LIBER_DESIGN_CHANGE_ACCENT;
    if (pStored->TaskbarStyle != pPending->TaskbarStyle)
        changes |= LIBER_DESIGN_CHANGE_TASKBAR;
    if (pStored->TaskbarAlignment != pPending->TaskbarAlignment)
        changes |= LIBER_DESIGN_CHANGE_ALIGNMENT;
    if (pStored->WallpaperDim != pPending->WallpaperDim)
        changes |= LIBER_DESIGN_CHANGE_DIM;
    if (pStored->Widgets != pPending->Widgets)
        changes |= LIBER_DESIGN_CHANGE_WIDGETS;
    if (pStored->Direction != pPending->Direction)
        changes |= LIBER_DESIGN_CHANGE_DIRECTION;
    if (pStored->TrayPosition != pPending->TrayPosition)
        changes |= LIBER_DESIGN_CHANGE_TRAY;
    if (pStored->StartColumns != pPending->StartColumns)
        changes |= LIBER_DESIGN_CHANGE_START_COLUMNS;
    if (pStored->StartRows != pPending->StartRows)
        changes |= LIBER_DESIGN_CHANGE_START_ROWS;
    if (pStored->StartStyle != pPending->StartStyle)
        changes |= LIBER_DESIGN_CHANGE_START_STYLE;
    if (lstrcmpiW(pStored->UiFont, pPending->UiFont) != 0)
        changes |= LIBER_DESIGN_CHANGE_FONT;
    return changes;
}

UINT
LiberDesign_Notifications(UINT changes)
{
    UINT notify = 0;

    assert((changes & ~LIBER_DESIGN_CHANGE_ALL) == 0);
    if (changes & LIBER_DESIGN_CHANGE_EXPERIENCE)
        notify |= LIBER_DESIGN_NOTIFY_EXPERIENCE | LIBER_DESIGN_NOTIFY_COMPOSITOR;
    if (changes & (LIBER_DESIGN_CHANGE_TINT | LIBER_DESIGN_CHANGE_ACCENT | LIBER_DESIGN_CHANGE_DIM))
        notify |= LIBER_DESIGN_NOTIFY_COLORS | LIBER_DESIGN_NOTIFY_COMPOSITOR;
    if (changes & LIBER_DESIGN_CHANGE_FONT)
        notify |= LIBER_DESIGN_NOTIFY_COLORS;
    if (changes & (LIBER_DESIGN_CHANGE_TASKBAR | LIBER_DESIGN_CHANGE_ALIGNMENT | LIBER_DESIGN_CHANGE_DIRECTION |
                   LIBER_DESIGN_CHANGE_TRAY))
        notify |= LIBER_DESIGN_NOTIFY_TASKBAR;
    if (changes & (LIBER_DESIGN_CHANGE_WIDGETS | LIBER_DESIGN_CHANGE_DIRECTION))
        notify |= LIBER_DESIGN_NOTIFY_WIDGETS;
    if (changes & (LIBER_DESIGN_CHANGE_START_COLUMNS | LIBER_DESIGN_CHANGE_START_ROWS | LIBER_DESIGN_CHANGE_START_STYLE |
                   LIBER_DESIGN_CHANGE_DIRECTION))
        notify |= LIBER_DESIGN_NOTIFY_START;
    assert((changes == 0) == (notify == 0));
    return notify;
}

VOID
LiberDesign_Rebase(const LIBER_DESIGN *pBase, const LIBER_DESIGN *pStored, LIBER_DESIGN *pPending)
{
    UINT edited;

    assert(pBase && pStored && pPending);
    edited = LiberDesign_Changes(pBase, pPending);
    if (!(edited & LIBER_DESIGN_CHANGE_EXPERIENCE))
        pPending->Experience = pStored->Experience;
    if (!(edited & LIBER_DESIGN_CHANGE_TINT))
        pPending->SurfaceTint = pStored->SurfaceTint;
    if (!(edited & LIBER_DESIGN_CHANGE_ACCENT))
        pPending->Accent = pStored->Accent;
    if (!(edited & LIBER_DESIGN_CHANGE_TASKBAR))
        pPending->TaskbarStyle = pStored->TaskbarStyle;
    if (!(edited & LIBER_DESIGN_CHANGE_ALIGNMENT))
        pPending->TaskbarAlignment = pStored->TaskbarAlignment;
    if (!(edited & LIBER_DESIGN_CHANGE_DIM))
        pPending->WallpaperDim = pStored->WallpaperDim;
    if (!(edited & LIBER_DESIGN_CHANGE_WIDGETS))
        pPending->Widgets = pStored->Widgets;
    if (!(edited & LIBER_DESIGN_CHANGE_DIRECTION))
        pPending->Direction = pStored->Direction;
    if (!(edited & LIBER_DESIGN_CHANGE_TRAY))
        pPending->TrayPosition = pStored->TrayPosition;
    if (!(edited & LIBER_DESIGN_CHANGE_START_COLUMNS))
        pPending->StartColumns = pStored->StartColumns;
    if (!(edited & LIBER_DESIGN_CHANGE_START_ROWS))
        pPending->StartRows = pStored->StartRows;
    if (!(edited & LIBER_DESIGN_CHANGE_START_STYLE))
        pPending->StartStyle = pStored->StartStyle;
    if (!(edited & LIBER_DESIGN_CHANGE_FONT))
        CopyMemory(pPending->UiFont, pStored->UiFont, sizeof(pPending->UiFont));
    assert((LiberDesign_Changes(pStored, pPending) & ~edited) == 0);
}
