/*
 * PROJECT:     LiberNT Explorer
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Liber dock and tray islands
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#define LIBER_DOCK_MAX_ITEMS 32
#define LIBER_DOCK_ORDER_MAX 64
#define LIBER_DOCK_DRAG_START 6
#define LIBER_DOCK_ORDER_KEY L"Software\\LiberNT\\Shell\\Dock"
#define LIBER_DOCK_PAD_X     8
#define LIBER_DOCK_PAD_Y     ((LIBER_DOCK_HEIGHT - LIBER_DOCK_CELL) / 2)
#define LIBER_CLASSIC_PAD    ((LIBER_TASKBAR_CLASSIC - LIBER_CLASSIC_CELL) / 2)
#define LIBER_DOCK_CELL_GAP  2
#define LIBER_TONGUE_HEIGHT  3
#define LIBER_TONGUE_RUNNING 8
#define LIBER_TRAY_BUTTON    36

#define LIBER_TASKBAR_STYLE_CAPSULE 0
#define LIBER_TASKBAR_STYLE_ROUNDED 1
#define LIBER_TASKBAR_STYLE_CLASSIC 2

typedef struct _LIBER_DOCK_METRICS
{
    UINT Style;
    UINT Placement;
    BOOL Touched;
    int Height;
    int Cell;
    int Icon;
    int PadX;
    int PadY;
    int Radius;
    int Reserve;
    int Gap;
} LIBER_DOCK_METRICS;
#define LIBER_TRAY_INSET     12
#define LIBER_DOCK_HOP       10
#define LIBER_DOCK_STACK_OFFSET 4
#define LIBER_LANGUAGE_WIDTH 40
#define LIBER_TRAY_BUTTON_PAD 10
#define LIBER_TRAY_ICON_GAP  10
#define LIBER_DOCK_DIVIDER_WIDTH 10
#define LIBER_DOCK_DIVIDER_INSET 12

typedef struct _LIBER_DOCK_LAYOUT
{
    RECT Dock;
    RECT Tray;
    RECT Divider;
    int DockWidthDip;
    int CellsLeft;
    int TrayBlock;
} LIBER_DOCK_LAYOUT;

typedef struct _LIBER_DOCK_ENTRY
{
    WCHAR szTarget[MAX_PATH];
    WCHAR szSource[MAX_PATH];
    HWND hwnd;
    HICON hIcon;
    BOOL bOwnsIcon;
    BOOL bPinned;
    UINT cWindows;
    WCHAR szTitle[128];
} LIBER_DOCK_ENTRY;

VOID LiberDock_Metrics(UINT style, UINT placement, BOOL touched, LIBER_DOCK_METRICS *pMetrics);
VOID LiberDock_Fit(LIBER_DOCK_METRICS *pMetrics, UINT cells, int trayWidthDip, int monitorWidthDip);
VOID LiberDock_KeepIcon(LIBER_DOCK_ENTRY *previous, LIBER_DOCK_ENTRY *next);

BOOL LiberDock_IsTaskWindow(HWND hwnd);
VOID LiberDock_Layout(const RECT *prcMonitor, UINT dpi, UINT cells, int trayWidthDip, LIBER_DOCK_METRICS *pMetrics,
                      LIBER_DOCK_LAYOUT *pLayout);
BOOL LiberDock_SameApp(LPCWSTR pszTarget, LPCWSTR pszImage);
UINT LiberDock_MergeOrder(LPCWSTR const *pFirst, UINT cFirst, LPCWSTR const *pThen, UINT cThen, LPCWSTR *pOut, UINT cMax);
VOID LiberDock_SortByOrder(LPCWSTR const *pKeys, UINT cKeys, LPCWSTR const *pOrder, UINT cOrder, UINT *pPermutation);
UINT LiberDock_DropSlot(const RECT *pCells, UINT cCells, LONG x, BOOL rtl);
VOID LiberDock_AppName(LPCWSTR pszPath, LPWSTR pszName, UINT cchName);
#define LIBER_PREVIEW_THUMB_W 200
#define LIBER_PREVIEW_THUMB_H 120
#define LIBER_PREVIEW_MAX     8
#define LIBER_PREVIEW_DELAY   500
SIZE LiberDock_FitThumbnail(SIZE window, SIZE limit);
BOOL LiberPreview_Show(const HWND *pWindows, UINT cWindows, HICON hIcon, const RECT *prcAnchor);
VOID LiberPreview_Hide(VOID);
BOOL LiberPreview_IsOpen(VOID);
BOOL LiberPreview_Contains(POINT screen);
VOID LiberPreview_Destroy(VOID);
int LiberDock_Width(const LIBER_DOCK_METRICS *pMetrics, UINT cells);
double LiberDock_HopOffset(double progress);
BOOL LiberDock_LanguageLabel(LANGID langId, LPWSTR pszLabel, UINT cchLabel);
int LiberDock_SystemPillWidth(BOOL bBattery);
VOID LiberDock_WorkArea(const RECT *prcMonitor, UINT dpi, const LIBER_DOCK_METRICS *pMetrics, RECT *prcWork);
BOOL LiberDock_TrayReversed(UINT placement);
int LiberDock_TrayBlock(const LIBER_DOCK_METRICS *pMetrics, UINT cells, int trayWidthDip);
VOID LiberDock_CellRect(const RECT *prcDock, UINT dpi, const LIBER_DOCK_METRICS *pMetrics, int cellsLeftDip,
                        int trayBlockDip, UINT cells, UINT cell, RECT *prcCell);
int LiberDock_StackOffset(const LIBER_DOCK_METRICS *pMetrics);
VOID LiberDock_BlurBand(const RECT *prcMonitor, UINT dpi, const LIBER_DOCK_METRICS *pMetrics, RECT *prcBand);

struct ITrayWindow;
HRESULT LiberDock_Start(ITrayWindow *Tray);
VOID LiberDock_Stop(VOID);
VOID LiberDock_EndSession(VOID);
VOID LiberDock_Sync(ITrayWindow *Tray);
BOOL LiberDock_OpenStart(VOID);
BOOL LiberDock_ReservedWorkArea(HMONITOR hMonitor, RECT *prcWork);
