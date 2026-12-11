/*
 * PROJECT:     LiberNT Explorer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Liber dock placement and task window rules
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <windows.h>
#include <atlbase.h>
#include <math.h>
#include <liberui.h>

#include "experience.h"
#include "liberdock.h"

using namespace LiberUI;


BOOL LiberDock_IsTaskWindow(HWND hwnd)
{
    LONG_PTR exStyle;

    if (!IsWindow(hwnd) || !IsWindowVisible(hwnd))
        return FALSE;
    if (GetWindow(hwnd, GW_OWNER) != NULL)
        return FALSE;
    exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (exStyle & WS_EX_TOOLWINDOW)
        return FALSE;
    if ((GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD) != 0)
        return FALSE;
    return GetWindowTextLengthW(hwnd) > 0;
}

BOOL LiberDock_SameApp(LPCWSTR pszTarget, LPCWSTR pszImage)
{
    return pszTarget && pszImage && *pszTarget && *pszImage && !lstrcmpiW(pszTarget, pszImage);
}

static BOOL OrderContains(LPCWSTR const *pKeys, UINT cKeys, LPCWSTR pszKey)
{
    for (UINT i = 0; i < cKeys; i++)
    {
        if (!lstrcmpiW(pKeys[i], pszKey))
            return TRUE;
    }
    return FALSE;
}

UINT LiberDock_MergeOrder(LPCWSTR const *pFirst, UINT cFirst, LPCWSTR const *pThen, UINT cThen, LPCWSTR *pOut, UINT cMax)
{
    UINT count = 0;

    ATLASSERT((pFirst || !cFirst) && (pThen || !cThen) && pOut);
    for (UINT pass = 0; pass < 2; pass++)
    {
        LPCWSTR const *keys = pass ? pThen : pFirst;
        UINT cKeys = pass ? cThen : cFirst;
        for (UINT i = 0; i < cKeys && count < cMax; i++)
        {
            if (keys[i] && keys[i][0] && !OrderContains(pOut, count, keys[i]))
                pOut[count++] = keys[i];
        }
    }
    ATLASSERT(count <= cMax);
    return count;
}

static UINT OrderRank(LPCWSTR pszKey, LPCWSTR const *pOrder, UINT cOrder)
{
    if (pszKey && pszKey[0])
    {
        for (UINT i = 0; i < cOrder; i++)
        {
            if (!lstrcmpiW(pOrder[i], pszKey))
                return i;
        }
    }
    return cOrder;
}

VOID LiberDock_SortByOrder(LPCWSTR const *pKeys, UINT cKeys, LPCWSTR const *pOrder, UINT cOrder, UINT *pPermutation)
{
    ATLASSERT((pKeys || !cKeys) && (pOrder || !cOrder) && (pPermutation || !cKeys));
    for (UINT i = 0; i < cKeys; i++)
        pPermutation[i] = i;
    for (UINT i = 1; i < cKeys; i++)
    {
        UINT item = pPermutation[i], rank = OrderRank(pKeys[item], pOrder, cOrder), j = i;
        while (j > 0 && OrderRank(pKeys[pPermutation[j - 1]], pOrder, cOrder) > rank)
        {
            pPermutation[j] = pPermutation[j - 1];
            j--;
        }
        pPermutation[j] = item;
    }
}

UINT LiberDock_DropSlot(const RECT *pCells, UINT cCells, LONG x, BOOL rtl)
{
    ATLASSERT(pCells && cCells > 0);
    for (UINT i = 0; i < cCells; i++)
    {
        LONG center = (pCells[i].left + pCells[i].right) / 2;
        ATLASSERT(i == 0 || (rtl ? pCells[i].right <= pCells[i - 1].left : pCells[i].left >= pCells[i - 1].right));
        if (rtl ? x > center : x < center)
            return i;
    }
    return cCells - 1;
}

SIZE LiberDock_FitThumbnail(SIZE window, SIZE limit)
{
    SIZE size = { 0, 0 };

    if (window.cx <= 0 || window.cy <= 0 || limit.cx <= 0 || limit.cy <= 0)
        return size;
    if ((LONGLONG)window.cx * limit.cy >= (LONGLONG)window.cy * limit.cx)
    {
        size.cx = limit.cx;
        size.cy = max(1L, (LONG)((LONGLONG)window.cy * limit.cx / window.cx));
    }
    else
    {
        size.cy = limit.cy;
        size.cx = max(1L, (LONG)((LONGLONG)window.cx * limit.cy / window.cy));
    }
    return size;
}

VOID LiberDock_AppName(LPCWSTR pszPath, LPWSTR pszName, UINT cchName)
{
    ATLASSERT(pszName && cchName);
    pszName[0] = 0;
    if (!pszPath || !*pszPath)
        return;
    LPCWSTR name = pszPath;
    for (LPCWSTR p = pszPath; *p; p++)
    {
        if (*p == L'\\' || *p == L'/')
            name = p + 1;
    }
    lstrcpynW(pszName, name, (int)cchName);
    for (WCHAR *dot = pszName + lstrlenW(pszName); dot > pszName; dot--)
    {
        if (*dot == L'.')
        {
            *dot = 0;
            break;
        }
    }
}

VOID LiberDock_Metrics(UINT style, UINT placement, BOOL touched, LIBER_DOCK_METRICS *pMetrics)
{
    ATLASSERT(pMetrics && (placement & ~LIBER_PLACEMENT_ALL) == 0);
    ZeroMemory(pMetrics, sizeof(*pMetrics));
    if (style > LIBER_TASKBAR_STYLE_CLASSIC)
        style = LIBER_TASKBAR_STYLE_CAPSULE;
    pMetrics->Style = style;
    pMetrics->Placement = placement & LIBER_PLACEMENT_ALL;
    if (style == LIBER_TASKBAR_STYLE_CLASSIC)
    {
        pMetrics->Height = LIBER_TASKBAR_CLASSIC;
        pMetrics->Cell = LIBER_CLASSIC_CELL;
        pMetrics->Icon = LIBER_CLASSIC_ICON;
        pMetrics->PadX = LIBER_CLASSIC_PAD;
        pMetrics->PadY = LIBER_CLASSIC_PAD;
        pMetrics->Radius = 0;
        pMetrics->Reserve = LIBER_TASKBAR_CLASSIC;
        pMetrics->Gap = 0;
        return;
    }
    pMetrics->Touched = touched;
    pMetrics->Height = LIBER_DOCK_HEIGHT;
    pMetrics->Cell = LIBER_DOCK_CELL;
    pMetrics->Icon = LIBER_DOCK_ICON;
    pMetrics->PadX = LIBER_DOCK_PAD_X;
    pMetrics->PadY = LIBER_DOCK_PAD_Y;
    pMetrics->Radius = style == LIBER_TASKBAR_STYLE_ROUNDED ? LIBER_RADIUS_TASKBAR : LIBER_DOCK_HEIGHT / 2;
    pMetrics->Reserve = touched ? LIBER_TASKBAR_DOCK_TOUCHED : LIBER_TASKBAR_DOCK;
    pMetrics->Gap = (pMetrics->Reserve - LIBER_DOCK_HEIGHT) / 2;
}

VOID LiberDock_WorkArea(const RECT *prcMonitor, UINT dpi, const LIBER_DOCK_METRICS *pMetrics, RECT *prcWork)
{
    ATLASSERT(prcMonitor && prcWork && pMetrics && dpi != 0);
    *prcWork = *prcMonitor;
    prcWork->bottom = max(prcMonitor->top, prcMonitor->bottom - ScaleToDpi(pMetrics->Reserve, dpi));
}

BOOL LiberDock_TrayReversed(UINT placement)
{
    ATLASSERT((placement & ~LIBER_PLACEMENT_ALL) == 0);
    return !(placement & LIBER_PLACEMENT_RTL) != !(placement & LIBER_PLACEMENT_TRAY_START);
}

int LiberDock_TrayBlock(const LIBER_DOCK_METRICS *pMetrics, UINT cells, int trayWidthDip)
{
    ATLASSERT(pMetrics && cells > 0 && trayWidthDip >= 0);
    if (!(pMetrics->Placement & LIBER_PLACEMENT_TRAY_START))
        return 0;
    return trayWidthDip + LIBER_DOCK_CELL_GAP + (cells > 1 ? LIBER_DOCK_DIVIDER_WIDTH + LIBER_DOCK_CELL_GAP : 0);
}

VOID LiberDock_CellRect(const RECT *prcDock, UINT dpi, const LIBER_DOCK_METRICS *pMetrics, int cellsLeftDip,
                        int trayBlockDip, UINT cells, UINT cell, RECT *prcCell)
{
    ATLASSERT(prcDock && prcCell && pMetrics && dpi != 0 && cell < cells && trayBlockDip >= 0);
    ATLASSERT(trayBlockDip == 0 || (pMetrics->Placement & LIBER_PLACEMENT_TRAY_START));
    BOOL rtl = (pMetrics->Placement & LIBER_PLACEMENT_RTL) != 0;
    UINT slot = rtl ? cells - 1 - cell : cell;
    int left = cellsLeftDip + (int)slot * (pMetrics->Cell + LIBER_DOCK_CELL_GAP) +
               ((rtl ? cell == 0 : cell > 0) ? trayBlockDip : 0);
    prcCell->left = prcDock->left + ScaleToDpi(left, dpi);
    prcCell->top = prcDock->top + ScaleToDpi(pMetrics->PadY, dpi);
    prcCell->right = prcDock->left + ScaleToDpi(left + pMetrics->Cell, dpi);
    prcCell->bottom = prcDock->top + ScaleToDpi(pMetrics->PadY + pMetrics->Cell, dpi);
}

VOID LiberDock_BlurBand(const RECT *prcMonitor, UINT dpi, const LIBER_DOCK_METRICS *pMetrics, RECT *prcBand)
{
    ATLASSERT(prcMonitor && prcBand && pMetrics && dpi != 0);
    *prcBand = *prcMonitor;
    prcBand->top = prcMonitor->bottom - ScaleToDpi(pMetrics->Reserve, dpi);
}

int LiberDock_StackOffset(const LIBER_DOCK_METRICS *pMetrics)
{
    ATLASSERT(pMetrics);
    return (pMetrics->Placement & LIBER_PLACEMENT_RTL) ? -LIBER_DOCK_STACK_OFFSET : LIBER_DOCK_STACK_OFFSET;
}

int LiberDock_Width(const LIBER_DOCK_METRICS *pMetrics, UINT cells)
{
    ATLASSERT(pMetrics && cells > 0);
    return (int)cells * pMetrics->Cell + ((int)cells - 1) * LIBER_DOCK_CELL_GAP + 2 * pMetrics->PadX;
}

BOOL LiberDock_LanguageLabel(LANGID langId, LPWSTR pszLabel, UINT cchLabel)
{
    WCHAR szIso[9];

    if (!pszLabel || cchLabel < 4)
        return FALSE;
    pszLabel[0] = 0;
    if (!GetLocaleInfoW(MAKELCID(langId, SORT_DEFAULT), LOCALE_SISO639LANGNAME2, szIso, _countof(szIso)) || !szIso[0])
        return FALSE;
    lstrcpynW(pszLabel, szIso, cchLabel);
    CharUpperW(pszLabel);
    return TRUE;
}

double LiberDock_HopOffset(double progress)
{
    if (progress <= 0.0 || progress >= 1.0)
        return 0.0;
    return LIBER_DOCK_HOP * sin(3.14159265358979 * progress);
}

int LiberDock_SystemPillWidth(BOOL bBattery)
{
    int icons = bBattery ? 3 : 2;
    return 2 * LIBER_TRAY_BUTTON_PAD + icons * 20 + (icons - 1) * LIBER_TRAY_ICON_GAP;
}

VOID LiberDock_Fit(LIBER_DOCK_METRICS *pMetrics, UINT cells, int trayWidthDip, int monitorWidthDip)
{
    LIBER_DOCK_METRICS base;
    int trayBlock, fixed, cell;

    ATLASSERT(pMetrics && cells > 0 && trayWidthDip >= 0);
    LiberDock_Metrics(pMetrics->Style, pMetrics->Placement, pMetrics->Touched, &base);
    if (pMetrics->Placement & LIBER_PLACEMENT_CORNER)
        monitorWidthDip -= LIBER_TRAY_INSET;
    trayBlock = LiberDock_TrayBlock(&base, cells, trayWidthDip);
    fixed = 2 * base.PadX + trayBlock + ((int)cells - 1) * LIBER_DOCK_CELL_GAP;
    cell = base.Cell;
    if (fixed + (int)cells * cell > monitorWidthDip)
        cell = max(LIBER_TRAY_BUTTON, min(cell, (monitorWidthDip - fixed) / (int)cells));
    *pMetrics = base;
    pMetrics->Cell = cell;
    pMetrics->Icon = min(base.Icon, cell - (base.Cell - base.Icon));
    pMetrics->PadY = (base.Height - cell) / 2;
}

VOID LiberDock_KeepIcon(LIBER_DOCK_ENTRY *previous, LIBER_DOCK_ENTRY *next)
{
    ATLASSERT(previous && next);
    if (previous->bOwnsIcon)
        return;
    previous->hIcon = next->hIcon;
    previous->bOwnsIcon = next->bOwnsIcon;
    next->hIcon = NULL;
    next->bOwnsIcon = FALSE;
}

VOID LiberDock_Layout(const RECT *prcMonitor, UINT dpi, UINT cells, int trayWidthDip, LIBER_DOCK_METRICS *pMetrics,
                      LIBER_DOCK_LAYOUT *pLayout)
{
    ATLASSERT(prcMonitor && pMetrics && pLayout && dpi != 0 && cells > 0);
    LONG monitorWidth = prcMonitor->right - prcMonitor->left;
    int monitorWidthDip = MulDiv((int)monitorWidth, 96, (int)dpi);
    BOOL corner = (pMetrics->Placement & LIBER_PLACEMENT_CORNER) != 0;
    BOOL rtl = (pMetrics->Placement & LIBER_PLACEMENT_RTL) != 0;
    int trayBlock, groupWidth, dockWidth, trayHeight, inset;

    LiberDock_Fit(pMetrics, cells, trayWidthDip, monitorWidthDip);
    trayBlock = LiberDock_TrayBlock(pMetrics, cells, trayWidthDip);
    groupWidth = LiberDock_Width(pMetrics, cells) + trayBlock;
    dockWidth = ScaleToDpi(groupWidth, dpi);
    int dockHeight = ScaleToDpi(pMetrics->Height, dpi);
    int trayWidth = ScaleToDpi(trayWidthDip, dpi);
    trayHeight = ScaleToDpi(LIBER_TRAY_HEIGHT, dpi);
    inset = ScaleToDpi(LIBER_TRAY_INSET, dpi);

    pLayout->Dock.bottom = prcMonitor->bottom - ScaleToDpi(pMetrics->Gap, dpi);
    pLayout->Dock.top = pLayout->Dock.bottom - dockHeight;
    if (pMetrics->Style == LIBER_TASKBAR_STYLE_CLASSIC)
    {
        int group = !corner ? (monitorWidthDip - groupWidth) / 2 : rtl ? monitorWidthDip - groupWidth : 0;
        pLayout->Dock.left = prcMonitor->left;
        pLayout->Dock.right = prcMonitor->right;
        pLayout->DockWidthDip = monitorWidthDip;
        pLayout->CellsLeft = max(0, group) + pMetrics->PadX;
    }
    else
    {
        pLayout->Dock.left = !corner ? prcMonitor->left + (monitorWidth - dockWidth) / 2
                           : rtl     ? prcMonitor->right - inset - dockWidth
                                     : prcMonitor->left + inset;
        pLayout->Dock.right = pLayout->Dock.left + dockWidth;
        pLayout->DockWidthDip = groupWidth;
        pLayout->CellsLeft = pMetrics->PadX;
    }
    pLayout->TrayBlock = trayBlock;

    if (trayBlock)
    {
        int step = pMetrics->Cell + LIBER_DOCK_CELL_GAP;
        int divider = rtl ? pLayout->CellsLeft + (int)(cells - 1) * step
                          : pLayout->CellsLeft + step + trayWidthDip + LIBER_DOCK_CELL_GAP;
        int trayLeft = rtl ? divider + (cells > 1 ? LIBER_DOCK_DIVIDER_WIDTH + LIBER_DOCK_CELL_GAP : 0)
                           : pLayout->CellsLeft + step;
        pLayout->Tray.left = pLayout->Dock.left + ScaleToDpi(trayLeft, dpi);
        pLayout->Tray.right = pLayout->Dock.left + ScaleToDpi(trayLeft + trayWidthDip, dpi);
        pLayout->Tray.top = pLayout->Dock.top + ScaleToDpi(pMetrics->PadY, dpi);
        pLayout->Tray.bottom = pLayout->Dock.top + ScaleToDpi(pMetrics->PadY + pMetrics->Cell, dpi);
        if (cells > 1)
        {
            pLayout->Divider.left = pLayout->Dock.left + ScaleToDpi(divider, dpi);
            pLayout->Divider.right = pLayout->Dock.left + ScaleToDpi(divider + LIBER_DOCK_DIVIDER_WIDTH, dpi);
            pLayout->Divider.top = pLayout->Tray.top;
            pLayout->Divider.bottom = pLayout->Tray.bottom;
        }
        else
        {
            SetRectEmpty(&pLayout->Divider);
        }
        ATLASSERT(pLayout->Tray.left >= pLayout->Dock.left && pLayout->Tray.right <= pLayout->Dock.right);
        return;
    }

    pLayout->Tray.left = rtl ? prcMonitor->left + inset : prcMonitor->right - inset - trayWidth;
    pLayout->Tray.right = pLayout->Tray.left + trayWidth;
    pLayout->Tray.top = pLayout->Dock.top + (dockHeight - trayHeight) / 2;
    pLayout->Tray.bottom = pLayout->Tray.top + trayHeight;
    SetRectEmpty(&pLayout->Divider);
}
