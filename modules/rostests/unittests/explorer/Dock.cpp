/*
 * PROJECT:     LiberNT Explorer - Unit-tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test the Liber experience switch, dock placement and task window rules
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#include <windows.h>
#include <math.h>
#include <shlwapi.h>
#include <liberui.h>

#include "experience.h"
#include "liberdock.h"
#include "libershell.h"
#include "liberdesign.h"

static void CheckRect(const RECT &rc, LONG l, LONG t, LONG r, LONG b, const char *what)
{
    ok(rc.left == l && rc.top == t && rc.right == r && rc.bottom == b,
       "%s is (%ld,%ld,%ld,%ld), expected (%ld,%ld,%ld,%ld)\n", what, rc.left, rc.top, rc.right, rc.bottom, l, t, r, b);
}

/* A value as it is stored, for a test that changes it and puts it back unchanged */
typedef struct _SAVED_VALUE
{
    BOOL Present;
    DWORD Type;
    DWORD Size;
    BYTE *Data;
} SAVED_VALUE;

/* Opens a key of the product for a test, creating it only when it is missing */
static BOOL OpenTestKey(LPCWSTR path, HKEY *key, BOOL *created)
{
    *created = FALSE;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, key) == ERROR_SUCCESS)
        return TRUE;
    *created = TRUE;
    return RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, key, NULL) ==
           ERROR_SUCCESS;
}

static void CloseTestKey(LPCWSTR path, HKEY key, BOOL created)
{
    RegCloseKey(key);
    if (created)
        SHDeleteKeyW(HKEY_CURRENT_USER, path);
}

static BOOL SaveValue(HKEY key, LPCWSTR name, SAVED_VALUE *saved)
{
    DWORD size = 0;

    ZeroMemory(saved, sizeof(*saved));
    if (RegQueryValueExW(key, name, NULL, &saved->Type, NULL, &size) != ERROR_SUCCESS)
        return TRUE;
    saved->Present = TRUE;
    saved->Data = (BYTE *)LocalAlloc(LPTR, size ? size : 1);
    if (!saved->Data)
        return FALSE;
    saved->Size = size;
    return RegQueryValueExW(key, name, NULL, NULL, saved->Data, &size) == ERROR_SUCCESS;
}

static void RestoreValue(HKEY key, LPCWSTR name, const SAVED_VALUE *saved)
{
    if (saved->Present)
        RegSetValueExW(key, name, 0, saved->Type, saved->Data, saved->Size);
    else
        RegDeleteValueW(key, name);
    LocalFree(saved->Data);
}

static LIBER_DOCK_METRICS g_Capsule;

static void TestStyles()
{
    LIBER_DOCK_METRICS rounded, classic, touched, left;
    RECT monitor = { 0, 0, 1920, 1080 }, work;
    LIBER_DOCK_LAYOUT layout;

    ok(g_Capsule.Style == LIBER_TASKBAR_STYLE_CAPSULE && g_Capsule.Height == 60 && g_Capsule.Cell == 48 &&
           g_Capsule.Icon == 36 && g_Capsule.Radius == 30 && g_Capsule.Reserve == 76 && g_Capsule.Gap == 8,
       "the floating capsule dock\n");
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_ROUNDED, 0, FALSE, &rounded);
    ok(rounded.Radius == LIBER_RADIUS_TASKBAR && rounded.Height == 60 && rounded.Reserve == 76,
       "the rounded rectangle has the 16 px taskbar radius\n");
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, 0, TRUE, &touched);
    ok(touched.Touched && touched.Reserve == LIBER_TASKBAR_DOCK_TOUCHED && touched.Gap == 0,
       "a window touching the dock shrinks the reserve to 60 and drops the gap\n");
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CLASSIC, 0, TRUE, &classic);
    ok(classic.Height == 48 && classic.Cell == 40 && classic.Icon == 26 && classic.Radius == 0 &&
           classic.Reserve == 48 && !classic.Touched,
       "the classic taskbar: 48 high, 40 cells, 26 icons, never touched\n");
    LiberDock_Metrics(7, 0, FALSE, &left);
    ok(left.Style == LIBER_TASKBAR_STYLE_CAPSULE, "an unknown style falls back to the capsule\n");

    LiberDock_WorkArea(&monitor, 96, &touched, &work);
    ok(work.bottom == 1080 - 60, "touched work area: %ld\n", work.bottom);
    LiberDock_WorkArea(&monitor, 96, &classic, &work);
    ok(work.bottom == 1080 - 48, "classic work area: %ld\n", work.bottom);

    LiberDock_Layout(&monitor, 96, 5, 112, &touched, &layout);
    ok(layout.Dock.bottom == 1080 && layout.Dock.top == 1020, "a touched dock sits on the screen edge\n");
    LiberDock_Layout(&monitor, 96, 5, 112, &classic, &layout);
    CheckRect(layout.Dock, 0, 1032, 1920, 1080, "the classic bar spans the monitor");
    ok(layout.DockWidthDip == 1920, "the classic bar is the monitor width\n");
    ok(layout.CellsLeft == (1920 - LiberDock_Width(&classic, 5)) / 2 + classic.PadX,
       "centered classic icons: %d\n", layout.CellsLeft);
    ok((layout.Tray.top + layout.Tray.bottom) == (layout.Dock.top + layout.Dock.bottom),
       "the tray stays on the bar's center line\n");

    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CLASSIC, LIBER_PLACEMENT_CORNER, FALSE, &left);
    LiberDock_Layout(&monitor, 96, 5, 112, &left, &layout);
    ok(layout.CellsLeft == left.PadX, "corner classic icons start at the padding\n");
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_CORNER, FALSE, &left);
    LiberDock_Layout(&monitor, 96, 5, 112, &left, &layout);
    ok(layout.Dock.left == LIBER_TRAY_INSET && layout.DockWidthDip == LiberDock_Width(&left, 5),
       "a corner dock starts at the inset\n");
    RECT cell;
    LiberDock_CellRect(&layout.Dock, 96, &left, layout.CellsLeft, layout.TrayBlock, 5, 0, &cell);
    ok(cell.left == LIBER_TRAY_INSET + LIBER_DOCK_PAD_X, "its first cell follows the padding\n");

    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CLASSIC, 0, FALSE, &classic);
    LiberDock_Layout(&monitor, 96, 3, 112, &classic, &layout);
    LiberDock_CellRect(&layout.Dock, 96, &classic, layout.CellsLeft, layout.TrayBlock, 3, 1, &cell);
    ok(cell.right - cell.left == 40 && cell.top == 1032 + LIBER_CLASSIC_PAD && cell.bottom == 1080 - LIBER_CLASSIC_PAD,
       "classic cells are 40 px and centered in the bar\n");
    RECT band;
    LiberDock_BlurBand(&monitor, 96, &touched, &band);
    ok(band.top == 1080 - 60, "bands follow the reserve\n");
}

static void TestLayout()
{
    RECT monitor = { 0, 0, 1920, 1080 };
    LIBER_DOCK_LAYOUT layout;

    ok(LiberDock_Width(&g_Capsule, 10) == 514, "ten cells make the spec's 514 px dock: %d\n", LiberDock_Width(&g_Capsule, 10));
    ok(LiberDock_Width(&g_Capsule, 1) == 64, "one cell: %d\n", LiberDock_Width(&g_Capsule, 1));
    WCHAR label[8];
    ok(LiberDock_LanguageLabel(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), label, _countof(label)) &&
       !wcscmp(label, L"ENG"), "English shows ENG: %S\n", label);
    ok(LiberDock_LanguageLabel(MAKELANGID(LANG_FRENCH, SUBLANG_FRENCH), label, _countof(label)) &&
       !wcscmp(label, L"FRA"), "French shows FRA: %S\n", label);
    ok(!LiberDock_LanguageLabel(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), label, 3), "a short buffer fails\n");
    ok(LiberDock_HopOffset(0.0) == 0.0 && LiberDock_HopOffset(1.0) == 0.0 && LiberDock_HopOffset(1.5) == 0.0,
       "the launch hop rests at both ends\n");
    ok(fabs(LiberDock_HopOffset(0.5) - LIBER_DOCK_HOP) < 0.001 && LiberDock_HopOffset(0.25) > 0.0 &&
       fabs(LiberDock_HopOffset(0.25) - LiberDock_HopOffset(0.75)) < 0.001, "the hop peaks halfway\n");
    ok(LiberDock_SystemPillWidth(TRUE) == 100 && LiberDock_SystemPillWidth(FALSE) == 70,
       "system group is %d px with a battery and %d px without\n", LiberDock_SystemPillWidth(TRUE),
       LiberDock_SystemPillWidth(FALSE));

    LiberDock_Layout(&monitor, 96, 5, 112, &g_Capsule, &layout);
    CheckRect(layout.Dock, (1920 - 264) / 2, 1080 - 8 - 60, (1920 - 264) / 2 + 264, 1080 - 8, "dock at 96 DPI");
    CheckRect(layout.Tray, 1920 - 12 - 112, 1012 + 6, 1920 - 12, 1012 + 6 + 48, "tray at 96 DPI");
    ok((layout.Tray.top + layout.Tray.bottom) == (layout.Dock.top + layout.Dock.bottom), "tray sits on the dock's center line\n");
    ok(LIBER_TASKBAR_DOCK - (1080 - layout.Dock.top) == 8, "dock fits the reserved 76 px\n");

    RECT second = { 1920, 0, 3840, 1080 };
    LiberDock_Layout(&second, 144, 1, 112, &g_Capsule, &layout);
    CheckRect(layout.Dock, 1920 + (1920 - 96) / 2, 1080 - 12 - 90, 1920 + (1920 - 96) / 2 + 96, 1080 - 12,
              "one cell at 144 DPI on a second monitor");
    CheckRect(layout.Tray, 3840 - 18 - 168, 978 + 9, 3840 - 18, 978 + 9 + 72, "tray at 144 DPI");
}

static void TestWorkArea()
{
    RECT monitor = { 0, 0, 1920, 1080 }, work;

    LiberDock_WorkArea(&monitor, 96, &g_Capsule, &work);
    CheckRect(work, 0, 0, 1920, 1080 - LIBER_TASKBAR_DOCK, "work area at 96 DPI");
    LIBER_DOCK_LAYOUT layout;
    LiberDock_Layout(&monitor, 96, 5, 112, &g_Capsule, &layout);
    ok(work.bottom <= layout.Dock.top && work.bottom <= layout.Tray.top, "the work area ends above the dock\n");

    RECT second = { 1920, -200, 3840, 880 };
    LiberDock_WorkArea(&second, 144, &g_Capsule, &work);
    CheckRect(work, 1920, -200, 3840, 880 - 114, "work area at 144 DPI on a second monitor");

    RECT tiny = { 0, 0, 640, 60 };
    LiberDock_WorkArea(&tiny, 96, &g_Capsule, &work);
    CheckRect(work, 0, 0, 640, 0, "a monitor shorter than the dock");
}

static void TestTaskWindows()
{
    HWND normal = CreateWindowExW(0, L"STATIC", L"Liber test window", WS_OVERLAPPEDWINDOW, -2000, -2000, 100, 100,
                                  NULL, NULL, NULL, NULL);
    HWND tool = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"Liber tool window", WS_POPUP, -2000, -2000, 100, 100,
                                NULL, NULL, NULL, NULL);
    HWND untitled = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPEDWINDOW, -2000, -2000, 100, 100, NULL, NULL, NULL,
                                    NULL);
    HWND owned = CreateWindowExW(0, L"STATIC", L"Liber owned window", WS_OVERLAPPEDWINDOW, -2000, -2000, 100, 100,
                                 normal, NULL, NULL, NULL);

    ok(normal && tool && untitled && owned, "test windows created\n");
    ok(!LiberDock_IsTaskWindow(normal), "a hidden window is not a task\n");
    ShowWindow(normal, SW_SHOWNOACTIVATE);
    ShowWindow(tool, SW_SHOWNOACTIVATE);
    ShowWindow(untitled, SW_SHOWNOACTIVATE);
    ShowWindow(owned, SW_SHOWNOACTIVATE);
    ok(LiberDock_IsTaskWindow(normal), "a visible titled top-level window is a task\n");
    ok(!LiberDock_IsTaskWindow(tool), "a tool window is not a task\n");
    ok(!LiberDock_IsTaskWindow(untitled), "an untitled window is not a task\n");
    ok(!LiberDock_IsTaskWindow(owned), "an owned window is not a task\n");
    ok(!LiberDock_IsTaskWindow(NULL), "NULL is not a task\n");
    DestroyWindow(owned);
    DestroyWindow(untitled);
    DestroyWindow(tool);
    DestroyWindow(normal);
    ok(!LiberDock_IsTaskWindow(normal), "a destroyed window is not a task\n");

    ok(LiberDock_SameApp(L"C:\\Windows\\notepad.exe", L"c:\\windows\\NOTEPAD.EXE"), "paths compare without case\n");
    ok(!LiberDock_SameApp(L"C:\\Windows\\notepad.exe", L"C:\\Windows\\regedit.exe"), "different apps\n");
    ok(!LiberDock_SameApp(L"", L"") && !LiberDock_SameApp(NULL, L"x"), "empty paths never match\n");
}

static void TestExperience()
{
    HKEY key;
    BOOL created;
    SAVED_VALUE saved;
    DWORD value;

    if (!OpenTestKey(LIBER_DESIGN_KEY, &key, &created))
    {
        skip("cannot open the design key\n");
        return;
    }
    if (!SaveValue(key, LIBER_EXPERIENCE_VALUE, &saved))
    {
        CloseTestKey(LIBER_DESIGN_KEY, key, created);
        skip("cannot save the experience value\n");
        return;
    }

    RegDeleteValueW(key, LIBER_EXPERIENCE_VALUE);
    ok(LiberExperience_Get() == LIBER_EXPERIENCE_CLASSIC && !LiberExperience_IsLiber(), "Classic by default\n");
    value = LIBER_EXPERIENCE_LIBER;
    RegSetValueExW(key, LIBER_EXPERIENCE_VALUE, 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    ok(LiberExperience_IsLiber(), "Liber when the value is 1\n");
    value = 7;
    RegSetValueExW(key, LIBER_EXPERIENCE_VALUE, 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    ok(LiberExperience_Get() == LIBER_EXPERIENCE_CLASSIC, "unknown values mean Classic\n");
    RegSetValueExW(key, LIBER_EXPERIENCE_VALUE, 0, REG_SZ, (BYTE *)L"1", 4);
    ok(LiberExperience_Get() == LIBER_EXPERIENCE_CLASSIC, "a string value means Classic\n");

    RestoreValue(key, LIBER_EXPERIENCE_VALUE, &saved);
    CloseTestKey(LIBER_DESIGN_KEY, key, created);
}

static void TestFlyoutOrigin()
{
    RECT monitor = { 0, 0, 1600, 900 }, tray = { 1317, 838, 1588, 886 }, dock = { 543, 832, 1057, 892 };
    POINT pt;

    LiberShell_FlyoutOrigin(&monitor, 96, &tray, 384, 474, LIBER_FLYOUT_RIGHT, &pt);
    ok(pt.x == 1588 - 384 && pt.y == 900 - 80 - 474, "control center sits above the reserved taskbar at %ld,%ld\n",
       pt.x, pt.y);
    LiberShell_FlyoutOrigin(&monitor, 96, &dock, 660, 700, LIBER_FLYOUT_MONITOR_CENTER, &pt);
    ok(pt.x == (1600 - 660) / 2 && pt.y == 900 - 80 - 700, "Start is centered at %ld,%ld\n", pt.x, pt.y);

    RECT edge = { 1500, 838, 1600, 886 };
    LiberShell_FlyoutOrigin(&monitor, 96, &edge, 384, 474, LIBER_FLYOUT_RIGHT, &pt);
    ok(pt.x == 1600 - 12 - 384, "kept 12 px from the right edge: %ld\n", pt.x);
    RECT left = { 0, 838, 50, 886 };
    LiberShell_FlyoutOrigin(&monitor, 96, &left, 384, 474, LIBER_FLYOUT_RIGHT, &pt);
    ok(pt.x == 12, "kept 12 px from the left edge: %ld\n", pt.x);
    LiberShell_FlyoutOrigin(&monitor, 96, &tray, 384, 2000, LIBER_FLYOUT_RIGHT, &pt);
    ok(pt.y == 12, "a tall flyout stays below the top inset: %ld\n", pt.y);
    LiberShell_FlyoutOrigin(&monitor, 144, &tray, 576, 600, LIBER_FLYOUT_RIGHT, &pt);
    ok(pt.y == 900 - 120 - 600, "gap and reserve scale with DPI: %ld\n", pt.y);

    RECT cell = { 100, 832, 148, 880 };
    LiberShell_FlyoutOrigin(&monitor, 96, &cell, 216, 180, LIBER_FLYOUT_ANCHOR_CENTER, &pt);
    ok(pt.x == 124 - 108, "a preview is centered on its dock icon: %ld\n", pt.x);
    RECT farLeft = { 12, 832, 60, 880 };
    LiberShell_FlyoutOrigin(&monitor, 96, &farLeft, 216, 180, LIBER_FLYOUT_ANCHOR_CENTER, &pt);
    ok(pt.x == 12, "a preview near the left edge keeps the inset: %ld\n", pt.x);
    RECT start = { 12, 832, 60, 880 };
    LiberShell_FlyoutOrigin(&monitor, 96, &start, 660, 700, LIBER_FLYOUT_ANCHOR_LEFT, &pt);
    ok(pt.x == 12, "Start opens at the left of a left-aligned taskbar: %ld\n", pt.x);
}

static void TestStack()
{
    RECT monitor = { 0, 0, 1366, 768 }, narrow = { 0, 0, 1280, 720 };
    RECT tray = { 1200, 700, 1354, 748 };
    POINT single, upper, lower;
    int room;

    room = LiberShell_StackRoom(&monitor, 96, 376, 12);
    ok(room == 288, "the room above a 376 px calendar on 1366x768: %d\n", room);
    ok(LiberShell_FitItems(room, 50, 98, 2) == 2, "two cards fit there: %u\n", LiberShell_FitItems(room, 50, 98, 2));
    ok(LiberShell_FitItems(LiberShell_StackRoom(&narrow, 96, 376, 12), 50, 98, 2) == 1, "one card fits on 1280x720\n");
    ok(LiberShell_FitItems(49, 50, 98, 2) == 0 && LiberShell_FitItems(50, 50, 98, 2) == 0 &&
           LiberShell_FitItems(148, 50, 98, 2) == 1 && LiberShell_FitItems(250, 50, 98, 2) == 2,
       "a card counts only when it fits whole: %u %u %u\n", LiberShell_FitItems(49, 50, 98, 2),
       LiberShell_FitItems(50, 50, 98, 2), LiberShell_FitItems(148, 50, 98, 2));

    LiberShell_FlyoutOrigin(&monitor, 96, &tray, 348, 376, LIBER_FLYOUT_RIGHT, &single);
    LiberShell_StackOrigin(&monitor, 96, &tray, 348, 250, 12, 376, LIBER_FLYOUT_RIGHT, &upper, &lower);
    ok(lower.x == single.x && lower.y == single.y && upper.x == single.x && upper.y == single.y - 12 - 250,
       "a stack that fits keeps the calendar in place: %ld,%ld above %ld,%ld\n", upper.x, upper.y, lower.x, lower.y);
    LiberShell_StackOrigin(&narrow, 96, &tray, 348, 350, 12, 376, LIBER_FLYOUT_RIGHT, &upper, &lower);
    ok(upper.y == LIBER_FLYOUT_INSET && lower.y == LIBER_FLYOUT_INSET + 350 + 12 && lower.x == upper.x,
       "a stack taller than the room starts at the top inset: %ld %ld\n", upper.y, lower.y);
}

typedef struct _PLACEMENT_CASE
{
    BOOL Classic;
    UINT Placement;
    LONG DockLeft;
    LONG DockRight;
    LONG TrayLeft;
    LONG TrayRight;
    int CellsLeft;
    LONG StartLeft;
    LONG LastLeft;
} PLACEMENT_CASE;

static const PLACEMENT_CASE g_Placements[] = {
    { FALSE, 0, 828, 1092, 1672, 1908, 8, 836, 1036 },
    { FALSE, LIBER_PLACEMENT_CORNER, 12, 276, 1672, 1908, 8, 20, 220 },
    { FALSE, LIBER_PLACEMENT_TRAY_START, 703, 1217, 761, 997, 8, 711, 1161 },
    { FALSE, LIBER_PLACEMENT_CORNER | LIBER_PLACEMENT_TRAY_START, 12, 526, 70, 306, 8, 20, 470 },
    { FALSE, LIBER_PLACEMENT_RTL, 828, 1092, 12, 248, 8, 1036, 836 },
    { FALSE, LIBER_PLACEMENT_RTL | LIBER_PLACEMENT_CORNER, 1644, 1908, 12, 248, 8, 1852, 1652 },
    { FALSE, LIBER_PLACEMENT_RTL | LIBER_PLACEMENT_TRAY_START, 703, 1217, 923, 1159, 8, 1161, 711 },
    { FALSE, LIBER_PLACEMENT_ALL, 1394, 1908, 1614, 1850, 8, 1852, 1402 },
    { TRUE, 0, 0, 1920, 1672, 1908, 856, 856, 1024 },
    { TRUE, LIBER_PLACEMENT_CORNER, 0, 1920, 1672, 1908, 4, 4, 172 },
    { TRUE, LIBER_PLACEMENT_TRAY_START, 0, 1920, 773, 1009, 731, 731, 1149 },
    { TRUE, LIBER_PLACEMENT_CORNER | LIBER_PLACEMENT_TRAY_START, 0, 1920, 46, 282, 4, 4, 422 },
    { TRUE, LIBER_PLACEMENT_RTL, 0, 1920, 12, 248, 856, 1024, 856 },
    { TRUE, LIBER_PLACEMENT_RTL | LIBER_PLACEMENT_CORNER, 0, 1920, 12, 248, 1708, 1876, 1708 },
    { TRUE, LIBER_PLACEMENT_RTL | LIBER_PLACEMENT_TRAY_START, 0, 1920, 911, 1147, 731, 1149, 731 },
    { TRUE, LIBER_PLACEMENT_ALL, 0, 1920, 1638, 1874, 1458, 1876, 1458 },
};

static void CheckSpan(const RECT &rc, LONG l, LONG r, const char *what, UINT style, UINT placement)
{
    ok(rc.left == l && rc.right == r, "style %u placement %u: %s spans %ld-%ld, expected %ld-%ld\n", style, placement,
       what, rc.left, rc.right, l, r);
}

static void TestPlacement()
{
    static const UINT Floating[] = { LIBER_TASKBAR_STYLE_CAPSULE, LIBER_TASKBAR_STYLE_ROUNDED };
    RECT monitor = { 0, 0, 1920, 1080 }, cell;
    LIBER_DOCK_METRICS metrics;
    LIBER_DOCK_LAYOUT layout;

    for (UINT i = 0; i < _countof(g_Placements); i++)
    {
        const PLACEMENT_CASE &c = g_Placements[i];
        for (UINT s = 0; s < (c.Classic ? 1u : _countof(Floating)); s++)
        {
            for (UINT touched = 0; touched < 2; touched++)
            {
                UINT style = c.Classic ? LIBER_TASKBAR_STYLE_CLASSIC : Floating[s];
                LiberDock_Metrics(style, c.Placement, touched, &metrics);
                ok(metrics.Placement == c.Placement, "the placement is kept: %u\n", metrics.Placement);
                LiberDock_Layout(&monitor, 96, 5, 236, &metrics, &layout);
                CheckSpan(layout.Dock, c.DockLeft, c.DockRight, "the dock", style, c.Placement);
                CheckSpan(layout.Tray, c.TrayLeft, c.TrayRight, "the tray", style, c.Placement);
                ok(layout.CellsLeft == c.CellsLeft, "style %u placement %u: cells start at %d, expected %d\n", style,
                   c.Placement, layout.CellsLeft, c.CellsLeft);
                ok(layout.Tray.top + layout.Tray.bottom == layout.Dock.top + layout.Dock.bottom,
                   "style %u placement %u: the tray stays on the dock's center line\n", style, c.Placement);
                LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 0, &cell);
                CheckSpan(cell, c.StartLeft, c.StartLeft + metrics.Cell, "Start", style, c.Placement);
                LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 4, &cell);
                CheckSpan(cell, c.LastLeft, c.LastLeft + metrics.Cell, "the last app", style, c.Placement);
                if (!(c.Placement & LIBER_PLACEMENT_TRAY_START))
                {
                    ok(layout.TrayBlock == 0 && IsRectEmpty(&layout.Divider),
                       "style %u placement %u: a corner tray adds nothing to the dock\n", style, c.Placement);
                    continue;
                }
                BOOL rtl = (c.Placement & LIBER_PLACEMENT_RTL) != 0;
                LONG divider = rtl ? c.TrayLeft - LIBER_DOCK_CELL_GAP - LIBER_DOCK_DIVIDER_WIDTH
                                   : c.TrayRight + LIBER_DOCK_CELL_GAP;
                ok(layout.TrayBlock == 236 + 2 * LIBER_DOCK_CELL_GAP + LIBER_DOCK_DIVIDER_WIDTH,
                   "style %u placement %u: the tray block is %d\n", style, c.Placement, layout.TrayBlock);
                ok(layout.DockWidthDip == (c.Classic ? 1920 : LiberDock_Width(&metrics, 5) + layout.TrayBlock),
                   "style %u placement %u: the dock grows by the tray: %d\n", style, c.Placement, layout.DockWidthDip);
                CheckSpan(layout.Divider, divider, divider + LIBER_DOCK_DIVIDER_WIDTH, "the divider", style, c.Placement);
                ok(layout.Tray.top == layout.Dock.top + metrics.PadY && layout.Tray.bottom == layout.Tray.top + metrics.Cell &&
                       layout.Divider.top == layout.Tray.top && layout.Divider.bottom == layout.Tray.bottom,
                   "style %u placement %u: the tray and the divider fill the cell row\n", style, c.Placement);
                LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 1, &cell);
                ok(rtl ? cell.right + LIBER_DOCK_CELL_GAP == layout.Divider.left
                       : cell.left == layout.Divider.right + LIBER_DOCK_CELL_GAP,
                   "style %u placement %u: the first app follows the divider: %ld-%ld\n", style, c.Placement, cell.left,
                   cell.right);
                LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 0, &cell);
                ok(rtl ? layout.Tray.right + LIBER_DOCK_CELL_GAP == cell.left
                       : cell.right + LIBER_DOCK_CELL_GAP == layout.Tray.left,
                   "style %u placement %u: the tray follows Start\n", style, c.Placement);
            }
        }
    }

    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 30, 236, &metrics, &layout);
    CheckSpan(layout.Dock, 78, 1842, "a wide centered dock holding its tray", 0, metrics.Placement);
    CheckSpan(layout.Tray, 136, 372, "the tray after Start in a wide dock", 0, metrics.Placement);
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 30, 236, &metrics, &layout);
    CheckSpan(layout.Dock, 78, 1842, "a wide right-to-left dock holding its tray", 0, metrics.Placement);
    CheckSpan(layout.Tray, 1548, 1784, "the tray before Start in a wide right-to-left dock", 0, metrics.Placement);
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CLASSIC, LIBER_PLACEMENT_TRAY_START, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 35, 236, &metrics, &layout);
    ok(layout.CellsLeft == 101, "many classic icons and the tray are centered as one group: %d\n", layout.CellsLeft);
    CheckSpan(layout.Tray, 143, 379, "the classic tray after Start", 2, metrics.Placement);
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CLASSIC, LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 35, 236, &metrics, &layout);
    ok(layout.CellsLeft == 101, "right to left, the classic group stays centered: %d\n", layout.CellsLeft);
    CheckSpan(layout.Tray, 1541, 1777, "the right-to-left classic tray before Start", 2, metrics.Placement);

    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 1, 236, &metrics, &layout);
    ok(layout.TrayBlock == 236 + LIBER_DOCK_CELL_GAP && IsRectEmpty(&layout.Divider),
       "without apps there is no divider: %d\n", layout.TrayBlock);
    CheckSpan(layout.Dock, 809, 1111, "a dock holding only Start and its tray", 0, metrics.Placement);
    CheckSpan(layout.Tray, 867, 1103, "the tray ends at the padding without apps", 0, metrics.Placement);
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 1, 236, &metrics, &layout);
    CheckSpan(layout.Tray, 817, 1053, "right to left, the tray starts at the padding without apps", 0, metrics.Placement);
    LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 1, 0, &cell);
    CheckSpan(cell, 1055, 1103, "right to left, Start ends the dock without apps", 0, metrics.Placement);

    RECT second = { 1920, 0, 3840, 1080 };
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_ALL, FALSE, &metrics);
    LiberDock_Layout(&second, 144, 5, 236, &metrics, &layout);
    CheckSpan(layout.Dock, 3051, 3822, "a right-to-left corner dock holding its tray at 144 DPI", 0, metrics.Placement);
    CheckSpan(layout.Tray, 3381, 3735, "its tray before Start at 144 DPI", 0, metrics.Placement);
    CheckSpan(layout.Divider, 3363, 3378, "its divider at 144 DPI", 0, metrics.Placement);
    LiberDock_CellRect(&layout.Dock, 144, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 0, &cell);
    CheckSpan(cell, 3738, 3810, "its Start cell at 144 DPI", 0, metrics.Placement);
    LiberDock_CellRect(&layout.Dock, 144, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 1, &cell);
    CheckSpan(cell, 3288, 3360, "its first app before the divider at 144 DPI", 0, metrics.Placement);

    ok(LiberDock_StackOffset(&g_Capsule) == LIBER_DOCK_STACK_OFFSET, "a stack peeks out to the right\n");
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_RTL, FALSE, &metrics);
    ok(LiberDock_StackOffset(&metrics) == -LIBER_DOCK_STACK_OFFSET, "right to left, a stack peeks out to the left\n");
}

static BOOL Mirrored(const RECT &rtl, const RECT &ltr, const RECT &monitor)
{
    return rtl.left == monitor.left + monitor.right - ltr.right && rtl.right == monitor.left + monitor.right - ltr.left &&
           rtl.top == ltr.top && rtl.bottom == ltr.bottom;
}

static void TestPlacementMirror()
{
    static const UINT Cells[] = { 1, 5, 12 };
    RECT monitor = { 0, 0, 1920, 1080 };
    UINT failures = 0, checks = 0;

    for (UINT style = LIBER_TASKBAR_STYLE_CAPSULE; style <= LIBER_TASKBAR_STYLE_CLASSIC; style++)
    {
        for (UINT placement = 0; placement <= LIBER_PLACEMENT_ALL; placement++)
        {
            if (placement & LIBER_PLACEMENT_RTL)
                continue;
            for (UINT touched = 0; touched < 2; touched++)
            {
                for (UINT n = 0; n < _countof(Cells); n++)
                {
                    LIBER_DOCK_METRICS ltrMetrics, rtlMetrics;
                    LIBER_DOCK_LAYOUT ltr, rtl;
                    UINT cells = Cells[n];
                    LiberDock_Metrics(style, placement, touched, &ltrMetrics);
                    LiberDock_Metrics(style, placement | LIBER_PLACEMENT_RTL, touched, &rtlMetrics);
                    LiberDock_Layout(&monitor, 96, cells, 236, &ltrMetrics, &ltr);
                    LiberDock_Layout(&monitor, 96, cells, 236, &rtlMetrics, &rtl);
                    checks++;
                    if (!Mirrored(rtl.Dock, ltr.Dock, monitor) || !Mirrored(rtl.Tray, ltr.Tray, monitor) ||
                        rtl.DockWidthDip != ltr.DockWidthDip || rtl.TrayBlock != ltr.TrayBlock ||
                        (!IsRectEmpty(&ltr.Divider) && !Mirrored(rtl.Divider, ltr.Divider, monitor)))
                    {
                        failures++;
                        continue;
                    }
                    for (UINT side = 0; side < 2; side++)
                    {
                        const LIBER_DOCK_METRICS &m = side ? rtlMetrics : ltrMetrics;
                        const LIBER_DOCK_LAYOUT &l = side ? rtl : ltr;
                        RECT start, cell, first, last;
                        LiberDock_CellRect(&l.Dock, 96, &m, l.CellsLeft, l.TrayBlock, cells, 0, &start);
                        LiberDock_CellRect(&l.Dock, 96, &m, l.CellsLeft, l.TrayBlock, cells, 0, &first);
                        LiberDock_CellRect(&l.Dock, 96, &m, l.CellsLeft, l.TrayBlock, cells, cells - 1, &last);
                        for (UINT i = 1; i < cells; i++)
                        {
                            LiberDock_CellRect(&l.Dock, 96, &m, l.CellsLeft, l.TrayBlock, cells, i, &cell);
                            if (side ? cell.right > start.left : cell.left < start.right)
                                failures++;
                            first.left = min(first.left, cell.left);
                            first.right = max(first.right, cell.right);
                        }
                        RECT group = { min(start.left, last.left), 0, max(start.right, last.right), 0 };
                        if (group.left != first.left || group.right != first.right)
                            failures++;
                        if (placement & LIBER_PLACEMENT_TRAY_START)
                        {
                            LONG gap = side ? start.left - l.Tray.right : l.Tray.left - start.right;
                            if (gap != LIBER_DOCK_CELL_GAP || l.Tray.left < l.Dock.left || l.Tray.right > l.Dock.right)
                                failures++;
                            if (IsRectEmpty(&l.Divider) != (cells == 1))
                                failures++;
                            for (UINT i = 1; i < cells; i++)
                            {
                                LiberDock_CellRect(&l.Dock, 96, &m, l.CellsLeft, l.TrayBlock, cells, i, &cell);
                                if (side ? cell.right > l.Divider.left || l.Divider.right > l.Tray.left
                                         : cell.left < l.Divider.right || l.Divider.left < l.Tray.right)
                                    failures++;
                            }
                        }
                        else
                        {
                            if (l.Tray.left < monitor.left + LIBER_TRAY_INSET ||
                                l.Tray.right > monitor.right - LIBER_TRAY_INSET)
                                failures++;
                            if (l.Tray.right > group.left && l.Tray.left < group.right)
                                failures++;
                            if (side ? l.Tray.left != monitor.left + LIBER_TRAY_INSET
                                     : l.Tray.right != monitor.right - LIBER_TRAY_INSET)
                                failures++;
                        }
                    }
                    for (UINT i = 0; i < cells; i++)
                    {
                        RECT a, b;
                        LiberDock_CellRect(&ltr.Dock, 96, &ltrMetrics, ltr.CellsLeft, ltr.TrayBlock, cells, i, &a);
                        LiberDock_CellRect(&rtl.Dock, 96, &rtlMetrics, rtl.CellsLeft, rtl.TrayBlock, cells, i, &b);
                        if (!Mirrored(b, a, monitor))
                            failures++;
                    }
                }
            }
        }
    }
    ok(checks == 3 * 4 * 2 * _countof(Cells), "every style, position, tray position and touch state ran: %u\n", checks);
    ok(failures == 0,
       "right to left mirrors the dock, tray, divider and every cell, Start leads in the reading direction and the "
       "tray sits at the far corner or inside the dock between Start and the apps: %u failures\n", failures);
}

static RECT CellSpan(UINT dpi, const LIBER_DOCK_METRICS &metrics, const LIBER_DOCK_LAYOUT &layout, UINT cells)
{
    RECT cell, all = { 0, 0, 0, 0 };

    for (UINT i = 0; i < cells; i++)
    {
        LiberDock_CellRect(&layout.Dock, dpi, &metrics, layout.CellsLeft, layout.TrayBlock, cells, i, &cell);
        UnionRect(&all, &all, &cell);
    }
    return all;
}

static void TestFit()
{
    static const struct
    {
        UINT Style;
        UINT Placement;
        UINT Cells;
        UINT Dpi;
        int Cell;
    } Crowded[] = {
        { LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START, 25, 96, 42 },
        { LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL, 25, 96, 42 },
        { LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_CORNER | LIBER_PLACEMENT_TRAY_START, 25, 96, 41 },
        { LIBER_TASKBAR_STYLE_CLASSIC, LIBER_PLACEMENT_TRAY_START, 28, 96, 37 },
        { LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START, 24, 144, 40 },
    };
    RECT monitor;

    for (UINT i = 0; i < _countof(Crowded); i++)
    {
        LIBER_DOCK_METRICS metrics, full;
        LIBER_DOCK_LAYOUT layout;
        RECT cells;

        SetRect(&monitor, 0, 0, Crowded[i].Dpi == 96 ? 1366 : 1920, Crowded[i].Dpi == 96 ? 768 : 1080);
        LiberDock_Metrics(Crowded[i].Style, Crowded[i].Placement, FALSE, &full);
        metrics = full;
        LiberDock_Layout(&monitor, Crowded[i].Dpi, Crowded[i].Cells, 236, &metrics, &layout);
        ok(metrics.Cell == Crowded[i].Cell && metrics.Icon == full.Icon - (full.Cell - Crowded[i].Cell),
           "style %u placement %u at %u DPI: %u cells shrink to %d with a %d icon: %d %d\n", Crowded[i].Style,
           Crowded[i].Placement, Crowded[i].Dpi, Crowded[i].Cells, Crowded[i].Cell,
           full.Icon - (full.Cell - Crowded[i].Cell), metrics.Cell, metrics.Icon);
        cells = CellSpan(Crowded[i].Dpi, metrics, layout, Crowded[i].Cells);
        ok(cells.left >= monitor.left && cells.right <= monitor.right,
           "style %u placement %u at %u DPI: every cell stays on the monitor: %ld-%ld of %ld\n", Crowded[i].Style,
           Crowded[i].Placement, Crowded[i].Dpi, cells.left, cells.right, monitor.right);
        ok(layout.Dock.left >= monitor.left && layout.Dock.right <= monitor.right,
           "style %u placement %u at %u DPI: the dock stays on the monitor: %ld-%ld\n", Crowded[i].Style,
           Crowded[i].Placement, Crowded[i].Dpi, layout.Dock.left, layout.Dock.right);
    }

    LIBER_DOCK_METRICS metrics;
    LIBER_DOCK_LAYOUT layout;
    SetRect(&monitor, 0, 0, 1366, 768);
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START, FALSE, &metrics);
    LiberDock_Layout(&monitor, 96, 10, 236, &metrics, &layout);
    ok(metrics.Cell == LIBER_DOCK_CELL && metrics.Icon == LIBER_DOCK_ICON && metrics.PadY == LIBER_DOCK_PAD_Y,
       "a dock that fits keeps its cell: %d %d %d\n", metrics.Cell, metrics.Icon, metrics.PadY);
}

static void TestKeepIcon()
{
    LIBER_DOCK_ENTRY previous, next;

    ZeroMemory(&previous, sizeof(previous));
    ZeroMemory(&next, sizeof(next));

    next.hIcon = (HICON)1;
    next.bOwnsIcon = TRUE;
    LiberDock_KeepIcon(&previous, &next);
    ok(previous.hIcon == (HICON)1 && previous.bOwnsIcon && !next.hIcon && !next.bOwnsIcon,
       "an entry without an icon takes the one its target yields: %p %d %p %d\n", previous.hIcon, previous.bOwnsIcon,
       next.hIcon, next.bOwnsIcon);

    previous.hIcon = (HICON)2;
    previous.bOwnsIcon = FALSE;
    next.hIcon = (HICON)3;
    LiberDock_KeepIcon(&previous, &next);
    ok(previous.hIcon == (HICON)3 && !previous.bOwnsIcon && !next.hIcon,
       "a borrowed icon follows the window's: %p %d\n", previous.hIcon, previous.bOwnsIcon);

    previous.hIcon = (HICON)4;
    previous.bOwnsIcon = TRUE;
    next.hIcon = (HICON)5;
    next.bOwnsIcon = TRUE;
    LiberDock_KeepIcon(&previous, &next);
    ok(previous.hIcon == (HICON)4 && previous.bOwnsIcon && next.hIcon == (HICON)5 && next.bOwnsIcon,
       "an owned icon stays and the new one is left to be freed: %p %p\n", previous.hIcon, next.hIcon);
}

static void TestPlacementFlyouts()
{
    static const struct
    {
        UINT Placement;
        LIBER_FLYOUT_PLACE Tray;
        LIBER_FLYOUT_PLACE Start;
    } Places[] = {
        { 0, LIBER_FLYOUT_RIGHT, LIBER_FLYOUT_MONITOR_CENTER },
        { LIBER_PLACEMENT_CORNER, LIBER_FLYOUT_RIGHT, LIBER_FLYOUT_ANCHOR_LEFT },
        { LIBER_PLACEMENT_RTL, LIBER_FLYOUT_ANCHOR_LEFT, LIBER_FLYOUT_MONITOR_CENTER },
        { LIBER_PLACEMENT_RTL | LIBER_PLACEMENT_CORNER, LIBER_FLYOUT_ANCHOR_LEFT, LIBER_FLYOUT_RIGHT },
        { LIBER_PLACEMENT_TRAY_START, LIBER_FLYOUT_ANCHOR_LEFT, LIBER_FLYOUT_MONITOR_CENTER },
        { LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_CORNER, LIBER_FLYOUT_ANCHOR_LEFT, LIBER_FLYOUT_ANCHOR_LEFT },
        { LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL, LIBER_FLYOUT_RIGHT, LIBER_FLYOUT_MONITOR_CENTER },
        { LIBER_PLACEMENT_ALL, LIBER_FLYOUT_RIGHT, LIBER_FLYOUT_RIGHT },
    };
    RECT monitor = { 0, 0, 1920, 1080 };

    for (UINT i = 0; i < _countof(Places); i++)
    {
        ok(LiberShell_TrayFlyoutPlace(Places[i].Placement) == Places[i].Tray, "placement %u: tray flyouts open %d\n",
           Places[i].Placement, LiberShell_TrayFlyoutPlace(Places[i].Placement));
        ok(LiberShell_StartFlyoutPlace(Places[i].Placement) == Places[i].Start, "placement %u: Start opens %d\n",
           Places[i].Placement, LiberShell_StartFlyoutPlace(Places[i].Placement));
        for (UINT style = LIBER_TASKBAR_STYLE_CAPSULE; style <= LIBER_TASKBAR_STYLE_CLASSIC; style++)
        {
            LIBER_DOCK_METRICS metrics;
            LIBER_DOCK_LAYOUT layout;
            RECT start;
            POINT pt;
            BOOL rtl = (Places[i].Placement & LIBER_PLACEMENT_RTL) != 0;

            LiberDock_Metrics(style, Places[i].Placement, FALSE, &metrics);
            LiberDock_Layout(&monitor, 96, 5, 236, &metrics, &layout);
            LiberShell_FlyoutOrigin(&monitor, 96, &layout.Tray, 384, 474, LiberShell_TrayFlyoutPlace(metrics.Placement),
                                    &pt);
            BOOL right = (Places[i].Placement & LIBER_PLACEMENT_TRAY_START)
                             ? rtl
                             : layout.Tray.left + layout.Tray.right > monitor.left + monitor.right;
            ok(right ? pt.x + 384 == layout.Tray.right : pt.x == layout.Tray.left,
               "style %u placement %u: the control center grows inward from the tray's outer edge: %ld\n", style,
               metrics.Placement, pt.x);
            LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 0, &start);
            LiberShell_FlyoutOrigin(&monitor, 96, &start, 660, 700, LiberShell_StartFlyoutPlace(metrics.Placement), &pt);
            LONG expected = !(metrics.Placement & LIBER_PLACEMENT_CORNER) ? (1920 - 660) / 2
                          : rtl ? min(1920L - LIBER_FLYOUT_INSET, start.right) - 660
                                : max((LONG)LIBER_FLYOUT_INSET, start.left);
            ok(pt.x == expected, "style %u placement %u: Start opens at %ld, expected %ld\n", style, metrics.Placement,
               pt.x, expected);
        }
    }

    RECT tray = { 580, 1018, 816, 1066 };
    POINT pt;
    LiberShell_FlyoutOrigin(&monitor, 96, &tray, 384, 474, LiberShell_TrayFlyoutPlace(LIBER_PLACEMENT_TRAY_START), &pt);
    ok(pt.x == 580, "a tray after Start opens its flyouts toward the apps: %ld\n", pt.x);
    RECT clock = { 1065, 1018, 1149, 1054 };
    LiberShell_FlyoutOrigin(&monitor, 96, &clock, 384, 474,
                            LiberShell_TrayFlyoutPlace(LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL), &pt);
    ok(pt.x == 1149 - 384, "a right-to-left clock next to Start opens its calendar toward the apps: %ld\n", pt.x);
    RECT start = { 1852, 1018, 1900, 1066 };
    LiberShell_FlyoutOrigin(&monitor, 96, &start, 660, 700,
                            LiberShell_StartFlyoutPlace(LIBER_PLACEMENT_CORNER | LIBER_PLACEMENT_RTL), &pt);
    ok(pt.x == 1900 - 660, "a right-to-left corner Start opens from its right edge: %ld\n", pt.x);
}

static void TestCalendarGrid()
{
    LIBER_CALENDAR_DAY days[LIBER_CALENDAR_CELLS];

    ok(LiberCalendar_DaysInMonth(2024, 2) == 29 && LiberCalendar_DaysInMonth(2026, 2) == 28 &&
       LiberCalendar_DaysInMonth(1900, 2) == 28 && LiberCalendar_DaysInMonth(2000, 2) == 29,
       "February follows the leap year rules\n");
    ok(LiberCalendar_DaysInMonth(2026, 11) == 30 && LiberCalendar_DaysInMonth(2026, 12) == 31 &&
       LiberCalendar_DaysInMonth(2026, 13) == 0, "month lengths\n");
    ok(LiberCalendar_DayOfWeek(2026, 11, 27) == 5 && LiberCalendar_DayOfWeek(2026, 11, 1) == 0 &&
       LiberCalendar_DayOfWeek(2000, 1, 1) == 6, "weekdays (0 is Sunday)\n");

    LiberCalendar_MonthGrid(2026, 11, 0, days);
    ok(days[0].wMonth == 11 && days[0].wDay == 1 && days[0].bInMonth, "November 2026 starts on a Sunday\n");
    ok(days[29].wDay == 30 && days[29].bInMonth && days[30].wMonth == 12 && days[30].wDay == 1 && !days[30].bInMonth,
       "the grid runs into December\n");

    LiberCalendar_MonthGrid(2026, 11, 1, days);
    ok(days[0].wMonth == 10 && days[0].wDay == 26 && !days[0].bInMonth && days[6].wDay == 1 && days[6].bInMonth,
       "a Monday-first grid matches the spec demo: %u/%u\n", days[0].wMonth, days[0].wDay);
    ok(days[32].wDay == 27 && days[32].wMonth == 11, "the 27th sits in the fifth row, column five\n");
    ok(days[41].wMonth == 12 && days[41].wDay == 6, "six full weeks: %u/%u\n", days[41].wMonth, days[41].wDay);

    LiberCalendar_MonthGrid(2027, 1, 0, days);
    ok(days[0].wYear == 2026 && days[0].wMonth == 12 && days[0].wDay == 27 && days[5].wYear == 2027 &&
       days[5].wDay == 1, "January 2027 reaches back into December 2026\n");
}

static void TestWallpaperMapping()
{
    RECT tray = { 1600 - 12 - 232, 900 - 62, 1600 - 12, 900 - 14 }, out;
    SIZE screen = { 1600, 900 }, wide = { 3200, 1800 }, tall = { 900, 1600 };

    LiberShell_MapToWallpaper(&tray, screen, wide, LIBER_WALLPAPER_FILL, &out);
    ok(out.left == 2 * tray.left && out.top == 2 * tray.top && out.right == 2 * tray.right && out.bottom == 2 * tray.bottom,
       "fill at the same aspect scales the rect: (%ld,%ld,%ld,%ld)\n", out.left, out.top, out.right, out.bottom);
    LiberShell_MapToWallpaper(&tray, screen, tall, LIBER_WALLPAPER_FILL, &out);
    ok(out.right <= 900 && out.left >= 0 && out.bottom > out.top, "fill crops a tall image: (%ld,%ld,%ld,%ld)\n",
       out.left, out.top, out.right, out.bottom);
    LiberShell_MapToWallpaper(&tray, screen, tall, LIBER_WALLPAPER_FIT, &out);
    ok(IsRectEmpty(&out), "fit leaves the bottom right corner outside a tall image\n");
    LiberShell_MapToWallpaper(&tray, screen, tall, LIBER_WALLPAPER_STRETCH, &out);
    ok(out.right == 894 && out.bottom == 1576, "stretch maps each axis: (%ld,%ld)\n",
       out.right, out.bottom);
    RECT center = { 790, 440, 810, 460 };
    SIZE image = { 100, 100 };
    LiberShell_MapToWallpaper(&center, screen, image, LIBER_WALLPAPER_CENTER, &out);
    ok(out.left == 40 && out.top == 40 && out.right == 60 && out.bottom == 60, "center keeps pixels 1:1\n");

    ok(LiberShell_Luminance(0xFF000000) == 0.0 && LiberShell_Luminance(0xFFFFFFFF) > 0.999, "black and white\n");
    ok(fabs(LiberShell_Luminance(0xFF808080) - 0.2159) < 0.001, "mid grey is linearised: %f\n",
       LiberShell_Luminance(0xFF808080));
    ok(LiberShell_Luminance(0xFF00FF00) > LiberShell_Luminance(0xFFFF0000) &&
       LiberShell_Luminance(0xFFFF0000) > LiberShell_Luminance(0xFF0000FF), "green is brightest, blue darkest\n");
}

static void TestMenuOrigin()
{
    RECT work = { 0, 0, 1600, 824 };
    POINT pt, anchor = { 800, 600 };

    LiberMenu_Origin(&work, anchor, 200, 100, FALSE, &pt);
    ok(pt.x == 800 && pt.y == 500, "a menu opens above and right of the pointer: %ld,%ld\n", pt.x, pt.y);
    LiberMenu_Origin(&work, anchor, 200, 100, TRUE, &pt);
    ok(pt.x == 600 && pt.y == 500, "a right-to-left menu opens above and left of the pointer: %ld,%ld\n", pt.x, pt.y);
    anchor.x = 100;
    LiberMenu_Origin(&work, anchor, 200, 100, TRUE, &pt);
    ok(pt.x == 100, "a right-to-left menu near the left edge opens to the right: %ld\n", pt.x);
    anchor.x = 1590;
    LiberMenu_Origin(&work, anchor, 200, 100, TRUE, &pt);
    ok(pt.x == 1390, "a right-to-left menu near the right edge still opens to the left: %ld\n", pt.x);
    RECT narrow = { 0, 0, 300, 824 };
    anchor.x = 150;
    LiberMenu_Origin(&narrow, anchor, 200, 100, TRUE, &pt);
    ok(pt.x == 100, "a right-to-left menu wider than both sides keeps inside the work area: %ld\n", pt.x);
    anchor.x = 1550;
    LiberMenu_Origin(&work, anchor, 200, 100, FALSE, &pt);
    ok(pt.x == 1350, "a menu near the right edge opens to the left: %ld\n", pt.x);
    anchor.x = 10;
    anchor.y = 50;
    LiberMenu_Origin(&work, anchor, 200, 100, FALSE, &pt);
    ok(pt.x == 10 && pt.y == 50, "a menu near the top opens below the pointer: %ld,%ld\n", pt.x, pt.y);
    anchor.y = 820;
    LiberMenu_Origin(&work, anchor, 200, 900, FALSE, &pt);
    ok(pt.y == 824 - 900, "a menu taller than the work area is pinned to its bottom: %ld\n", pt.y);
}

static void TestStartPins()
{
    static const LPCWSTR StartKey = L"Software\\LiberNT\\Shell\\Start";
    static WCHAR pins[64 * MAX_PATH + 1];
    UINT count = 0;
    HKEY key;
    BOOL created;
    SAVED_VALUE saved;

    if (!OpenTestKey(StartKey, &key, &created))
    {
        skip("cannot open the Start key\n");
        return;
    }
    if (!SaveValue(key, L"Pins", &saved))
    {
        CloseTestKey(StartKey, key, created);
        skip("cannot save the pin list\n");
        return;
    }
    RegDeleteValueW(key, L"Pins");
    ok(!LiberStart_LoadPins(pins, _countof(pins), &count) && count == 0 && pins[0] == 0, "no pins by default\n");
    ok(LiberStart_SetPinned(pins, L"C:\\Apps\\One.lnk", TRUE), "pin one\n");
    ok(LiberStart_LoadPins(pins, _countof(pins), &count) && count == 1 && !wcscmp(pins, L"C:\\Apps\\One.lnk"),
       "one pin stored\n");
    ok(LiberStart_SetPinned(pins, L"C:\\Apps\\Two.lnk", TRUE) && LiberStart_LoadPins(pins, _countof(pins), &count) &&
       count == 2, "pins append\n");
    ok(LiberStart_IsPinned(pins, L"c:\\apps\\two.LNK") && !LiberStart_IsPinned(pins, L"C:\\Apps\\Three.lnk"),
       "pins compare without case\n");
    ok(LiberStart_SetPinned(pins, L"C:\\APPS\\ONE.LNK", FALSE) && LiberStart_LoadPins(pins, _countof(pins), &count) &&
       count == 1 && !wcscmp(pins, L"C:\\Apps\\Two.lnk"), "unpin removes regardless of case\n");
    ok(LiberStart_SetPinned(pins, L"C:\\Apps\\Two.lnk", TRUE) && LiberStart_LoadPins(pins, _countof(pins), &count) &&
       count == 1, "pinning twice keeps one entry\n");
    ok(LiberStart_SetPinned(pins, L"C:\\Apps\\Two.lnk", FALSE) && LiberStart_LoadPins(pins, _countof(pins), &count) &&
       count == 0, "an empty pin list is kept as empty, not as the default\n");
    ok(!LiberStart_SetPinned(pins, L"", TRUE), "an empty path is refused\n");
    ok(!LiberStart_LoadPins(pins, 1, &count), "a tiny buffer is refused\n");

    ok(LiberStart_SetPinned(pins, L"C:\\Apps\\Long-one.lnk", TRUE) &&
           LiberStart_LoadPins(pins, _countof(pins), &count) &&
           LiberStart_SetPinned(pins, L"C:\\Apps\\Long-two.lnk", TRUE) &&
           LiberStart_LoadPins(pins, _countof(pins), &count) && count == 2,
       "two long pins loaded into the buffer\n");
    static const WCHAR Unterminated[] = L"C:\\A.lnk";
    ok(RegSetValueExW(key, L"Pins", 0, REG_MULTI_SZ, reinterpret_cast<const BYTE *>(Unterminated),
                      (DWORD)(lstrlenW(Unterminated) * sizeof(WCHAR))) == ERROR_SUCCESS,
       "store a list without its terminators\n");
    ok(LiberStart_LoadPins(pins, _countof(pins), &count) && count == 1 && !wcscmp(pins, Unterminated),
       "an unterminated list is read as one pin, not with stale pins after it: %u\n", count);
    WCHAR small2[8];
    ok(!LiberStart_LoadPins(small2, _countof(small2), &count) || small2[_countof(small2) - 1] == 0 ||
           small2[_countof(small2) - 2] == 0,
       "a short buffer never ends without a terminator\n");

    RestoreValue(key, L"Pins", &saved);
    CloseTestKey(StartKey, key, created);
}

static void TestStartGrid()
{
    ok(LIBER_START_COLUMNS_MIN == LIBER_DESIGN_START_COLUMNS_MIN && LIBER_START_COLUMNS_MAX == LIBER_DESIGN_START_COLUMNS_MAX &&
       LIBER_START_COLUMNS_DEFAULT == LIBER_DESIGN_START_COLUMNS_DEFAULT,
       "Explorer and Settings agree on the columns\n");
    ok(LIBER_START_ROWS_MIN == LIBER_DESIGN_START_ROWS_MIN && LIBER_START_ROWS_MAX == LIBER_DESIGN_START_ROWS_MAX &&
       LIBER_START_ROWS_DEFAULT == LIBER_DESIGN_START_ROWS_DEFAULT,
       "Explorer and Settings agree on the rows\n");
    ok(LIBER_START_STYLE_LIBER == LIBER_DESIGN_START_LIBER && LIBER_START_STYLE_CLASSIC == LIBER_DESIGN_START_CLASSIC,
       "Explorer and Settings agree on the styles\n");

    ok(LiberStart_GridWidth(LIBER_START_COLUMNS_DEFAULT) == 660, "the default grid keeps the 660 width, got %d\n",
       LiberStart_GridWidth(LIBER_START_COLUMNS_DEFAULT));
    ok(LiberStart_GridWidth(4) == 660 - 2 * LIBER_START_TILE_PITCH && LiberStart_GridWidth(8) == 660 + 2 * LIBER_START_TILE_PITCH,
       "each column adds one tile pitch: %d %d\n", LiberStart_GridWidth(4), LiberStart_GridWidth(8));
    for (UINT columns = LIBER_START_COLUMNS_MIN; columns < LIBER_START_COLUMNS_MAX; columns++)
    {
        int tile = (LiberStart_GridWidth(columns) - 64 - (int)(columns - 1) * LIBER_START_GAP) / (int)columns;
        ok(tile >= 96 && tile <= 99, "%u columns give %d dip tiles\n", columns, tile);
        ok(LiberStart_GridWidth(columns + 1) > LiberStart_GridWidth(columns), "%u columns are narrower than %u\n",
           columns, columns + 1);
    }

    ok(LiberStart_RecentRows(LIBER_START_ROWS_DEFAULT) == LIBER_START_RECENT_ROWS,
       "the default grid keeps three recommended rows, got %u\n", LiberStart_RecentRows(LIBER_START_ROWS_DEFAULT));
    ok(LiberStart_RecentRows(2) == 3, "two rows keep three recommended rows, got %u\n", LiberStart_RecentRows(2));
    ok(LiberStart_RecentRows(4) == 1, "four rows leave one recommended row, got %u\n", LiberStart_RecentRows(4));
    ok(LiberStart_RecentRows(5) == 0, "five rows leave no room for recommendations, got %u\n",
       LiberStart_RecentRows(5));
    for (UINT rows = LIBER_START_ROWS_MIN; rows <= LIBER_START_ROWS_MAX; rows++)
    {
        UINT recent = LiberStart_RecentRows(rows);
        int height = (int)rows * (LIBER_START_TILE_H + LIBER_START_GAP) + (recent ? LIBER_START_RECENT_HEAD : 0) +
                     (int)recent * (LIBER_START_ROW_H + LIBER_START_GAP);
        ok(height <= LIBER_START_ROWS_DEFAULT * (LIBER_START_TILE_H + LIBER_START_GAP) + LIBER_START_RECENT_HEAD +
                         LIBER_START_RECENT_ROWS * (LIBER_START_ROW_H + LIBER_START_GAP),
           "%u rows stay within the default height: %d\n", rows, height);
    }

    ok(LiberStart_TileSlot(0, 6, FALSE) == 0 && LiberStart_TileSlot(5, 6, FALSE) == 5 &&
       LiberStart_TileSlot(13, 6, FALSE) == 13,
       "left to right keeps the order\n");
    ok(LiberStart_TileSlot(0, 6, TRUE) == 5 && LiberStart_TileSlot(5, 6, TRUE) == 0, "right to left mirrors a row\n");
    ok(LiberStart_TileSlot(6, 6, TRUE) == 11 && LiberStart_TileSlot(13, 6, TRUE) == 16,
       "right to left stays in the same row\n");
    ok(LiberStart_TileSlot(0, 1, TRUE) == 0 && LiberStart_TileSlot(7, 1, TRUE) == 7, "a list is not mirrored\n");
    for (UINT columns = LIBER_START_COLUMNS_MIN; columns <= LIBER_START_COLUMNS_MAX; columns++)
    {
        UINT count = columns * LIBER_START_ROWS_MAX;
        BOOL bijective = TRUE;
        for (UINT i = 0; i < count; i++)
        {
            UINT slot = LiberStart_TileSlot(i, columns, TRUE);
            if (slot >= count || LiberStart_TileSlot(slot, columns, TRUE) != i || slot / columns != i / columns)
                bijective = FALSE;
        }
        ok(bijective, "%u columns: mirroring maps each tile to one cell of its row\n", columns);
    }

    ok(LiberStart_TreeIndent(0) == 0 && LiberStart_TreeIndent(1) == LIBER_START_TREE_INDENT &&
       LiberStart_TreeIndent(2) == 2 * LIBER_START_TREE_INDENT,
       "each tree level indents by one step\n");
    ok(LiberStart_TreeIndent(LIBER_START_TREE_DEPTH) == LIBER_START_TREE_DEPTH * LIBER_START_TREE_INDENT &&
       LiberStart_TreeIndent(LIBER_START_TREE_DEPTH + 5) == LIBER_START_TREE_DEPTH * LIBER_START_TREE_INDENT,
       "deep levels stop indenting\n");

    ok(LiberStart_ScrollOffset(0, 100, 8, 40, 1) == 8, "an 8x5 grid scrolls by eight\n");
    ok(LiberStart_ScrollOffset(56, 100, 8, 40, 1) == 64 && LiberStart_ScrollOffset(64, 100, 8, 40, 1) == 64,
       "an 8x5 grid stops on the last full page\n");
    ok(LiberStart_ScrollOffset(0, 8, 4, 8, 1) == 0, "a full 4x2 grid does not scroll\n");
    ok(LiberStart_ScrollOffset(0, 9, 4, 8, 1) == 4, "a ninth pin scrolls a 4x2 grid by a row\n");
    ok(LiberStart_ScrollOffset(48, 50, 8, 40, 0) == 16, "a stale offset is clamped to the last page, got %u\n",
       LiberStart_ScrollOffset(48, 50, 8, 40, 0));
    ok(LiberStart_ScrollOffset(12, 10, 6, 18, 0) == 0, "an offset is dropped when everything fits\n");
    ok(LiberStart_ScrollOffset(0, 30, 1, 10, 3) == 3 && LiberStart_ScrollOffset(18, 30, 1, 10, 3) == 20,
       "the classic list scrolls by three rows and stops at the end\n");

    ok(LiberExperience_RangeValue(4, 4, 8, 6) == 4 && LiberExperience_RangeValue(8, 4, 8, 6) == 8,
       "the bounds are accepted\n");
    ok(LiberExperience_RangeValue(3, 4, 8, 6) == 6 && LiberExperience_RangeValue(9, 4, 8, 6) == 6 &&
       LiberExperience_RangeValue(0xFFFFFFFF, 4, 8, 6) == 6,
       "values outside the range mean the default\n");
}

static void TestStartDesignValues()
{
    static const LPCWSTR Names[] = { L"StartColumns", L"StartRows", L"StartStyle" };
    SAVED_VALUE saved[_countof(Names)];
    DWORD value;
    UINT columns = 0, rows = 0;
    HKEY key;
    BOOL created;

    if (!OpenTestKey(LIBER_DESIGN_KEY, &key, &created))
    {
        skip("cannot open the design key\n");
        return;
    }
    for (UINT i = 0; i < _countof(Names); i++)
    {
        if (SaveValue(key, Names[i], &saved[i]))
            RegDeleteValueW(key, Names[i]);
        else
        {
            while (i--)
                RestoreValue(key, Names[i], &saved[i]);
            CloseTestKey(LIBER_DESIGN_KEY, key, created);
            skip("cannot save the Start values\n");
            return;
        }
    }

    LiberExperience_StartGrid(&columns, &rows);
    ok(columns == 6 && rows == 3, "the default grid is 6x3, got %ux%u\n", columns, rows);
    ok(LiberExperience_StartStyle() == LIBER_START_STYLE_CLASSIC, "the classic Start menu by default\n");
    value = 8;
    RegSetValueExW(key, L"StartColumns", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    value = 5;
    RegSetValueExW(key, L"StartRows", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    value = LIBER_START_STYLE_LIBER;
    RegSetValueExW(key, L"StartStyle", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    LiberExperience_StartGrid(&columns, &rows);
    ok(columns == 8 && rows == 5, "the stored grid is read, got %ux%u\n", columns, rows);
    ok(LiberExperience_StartStyle() == LIBER_START_STYLE_LIBER, "the Liber Start menu is read\n");
    value = 2;
    RegSetValueExW(key, L"StartColumns", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    value = 9;
    RegSetValueExW(key, L"StartRows", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    RegSetValueExW(key, L"StartStyle", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    LiberExperience_StartGrid(&columns, &rows);
    ok(columns == 6 && rows == 3, "an unknown grid means the default, got %ux%u\n", columns, rows);
    ok(LiberExperience_StartStyle() == LIBER_START_STYLE_CLASSIC, "an unknown style means the classic Start menu\n");

    for (UINT i = 0; i < _countof(Names); i++)
        RestoreValue(key, Names[i], &saved[i]);
    CloseTestKey(LIBER_DESIGN_KEY, key, created);
}

static void TestRecentHelpers()
{
    SYSTEMTIME now = { 2026, 11, 5, 27, 11, 20, 0, 0 }, then = now;
    WCHAR text[64], time[32];

    LiberStart_FormatWhen(&now, &then, text, _countof(text));
    ok(!wcscmp(text, L"Just now"), "same minute: %S\n", text);
    then.wMinute = 20 - 41 + 60;
    then.wHour = 10;
    LiberStart_FormatWhen(&now, &then, text, _countof(text));
    ok(!wcscmp(text, L"41 min ago"), "41 minutes: %S\n", text);
    then = now;
    then.wHour = 6;
    then.wMinute = 18;
    GetTimeFormatW(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &then, NULL, time, _countof(time));
    LiberStart_FormatWhen(&now, &then, text, _countof(text));
    ok(!wcsncmp(text, L"Today ", 6) && !wcscmp(text + 6, time), "earlier today: %S\n", text);
    then.wDay = 26;
    LiberStart_FormatWhen(&now, &then, text, _countof(text));
    ok(!wcsncmp(text, L"Yesterday ", 10), "yesterday: %S\n", text);
    SYSTEMTIME first = { 2026, 12, 2, 1, 0, 5, 0, 0 }, last = { 2026, 11, 1, 30, 23, 50, 0, 0 };
    LiberStart_FormatWhen(&first, &last, text, _countof(text));
    ok(!wcscmp(text, L"15 min ago"), "minutes across midnight and a month: %S\n", text);
    then.wDay = 20;
    LiberStart_FormatWhen(&now, &then, text, _countof(text));
    ok(wcsncmp(text, L"Today", 5) && wcsncmp(text, L"Yesterday", 9) && text[0], "older shows a date: %S\n", text);

    ok(LiberStart_ScrollOffset(0, 40, 6, 18, 1) == 6, "one row down\n");
    ok(LiberStart_ScrollOffset(18, 40, 6, 18, 1) == 24, "last full page starts at 24\n");
    ok(LiberStart_ScrollOffset(24, 40, 6, 18, 1) == 24, "does not scroll past the end\n");
    ok(LiberStart_ScrollOffset(6, 40, 6, 18, -1) == 0 && LiberStart_ScrollOffset(0, 40, 6, 18, -1) == 0,
       "scrolls back to the top and no further\n");
    ok(LiberStart_ScrollOffset(0, 10, 6, 18, 1) == 0, "nothing to scroll when everything fits\n");

    LIBER_RECENT_FILE files[6];
    UINT count = LiberStart_LoadRecentFiles(files, _countof(files));
    ok(count <= 6, "at most six recent files: %u\n", count);
    for (UINT i = 1; i < count; i++)
    {
        FILETIME a, b;
        SystemTimeToFileTime(&files[i - 1].stWritten, &a);
        SystemTimeToFileTime(&files[i].stWritten, &b);
        ok(CompareFileTime(&a, &b) >= 0, "recent file %u is not newer than the one before\n", i);
        ok(GetFileAttributesW(files[i].szLink) != INVALID_FILE_ATTRIBUTES, "recent link %u exists\n", i);
    }
    ok(LiberStart_LoadRecentFiles(files, 0) == 0, "no room returns nothing\n");
}

static void TestDesignValues()
{
    HKEY key;
    SAVED_VALUE savedTint, savedFont;
    DWORD value;
    WCHAR font[LF_FACESIZE];
    BOOL created;

    if (!OpenTestKey(LIBER_DESIGN_KEY, &key, &created))
    {
        skip("cannot open the design key\n");
        return;
    }
    if (!SaveValue(key, L"SurfaceTint", &savedTint))
    {
        CloseTestKey(LIBER_DESIGN_KEY, key, created);
        skip("cannot save the tint\n");
        return;
    }
    if (!SaveValue(key, L"UiFont", &savedFont))
    {
        RestoreValue(key, L"SurfaceTint", &savedTint);
        CloseTestKey(LIBER_DESIGN_KEY, key, created);
        skip("cannot save the desktop font\n");
        return;
    }

    RegDeleteValueW(key, L"SurfaceTint");
    ok(LiberExperience_SurfaceTint() == 2, "Vivid tint by default\n");
    value = 2;
    RegSetValueExW(key, L"SurfaceTint", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    ok(LiberExperience_SurfaceTint() == 2, "Vivid tint\n");
    value = 9;
    RegSetValueExW(key, L"SurfaceTint", 0, REG_DWORD, (BYTE *)&value, sizeof(value));
    ok(LiberExperience_SurfaceTint() == 2, "unknown tint means Vivid\n");

    RegDeleteValueW(key, L"UiFont");
    ok(!LiberExperience_UiFont(font, _countof(font)) && font[0] == 0, "no desktop font by default\n");
    RegSetValueExW(key, L"UiFont", 0, REG_SZ, (BYTE *)L"Verdana", sizeof(L"Verdana"));
    ok(LiberExperience_UiFont(font, _countof(font)) && !wcscmp(font, L"Verdana"), "desktop font %ls\n", font);
    ok(!LiberExperience_UiFont(font, 3) && font[0] == 0, "a short buffer is refused\n");
    ok(!LiberExperience_UiFont(NULL, 10), "NULL buffer\n");

    RestoreValue(key, L"SurfaceTint", &savedTint);
    RestoreValue(key, L"UiFont", &savedFont);
    CloseTestKey(LIBER_DESIGN_KEY, key, created);
}

static void TestStartSearch()
{
    ok(LiberStart_Matches(L"Notepad", L""), "an empty query matches everything\n");
    ok(LiberStart_Matches(L"Notepad", NULL), "a NULL query matches everything\n");
    ok(LiberStart_Matches(L"Notepad", L"pad"), "substring\n");
    ok(LiberStart_Matches(L"Command Prompt", L"PROMPT"), "case-insensitive\n");
    ok(!LiberStart_Matches(L"Notepad", L"paint"), "no match\n");
    ok(!LiberStart_Matches(L"", L"a") && !LiberStart_Matches(NULL, L"a"), "empty names never match a query\n");
}

static void TestWallpaperCache()
{
    RECT tray = { 0, 0, 200, 48 }, other = { 100, 100, 300, 148 };
    double first = -1.0, second = -2.0, moved = -3.0;
    LARGE_INTEGER freq, t0, t1;

    if (!LiberShell_WallpaperLuma(&tray, &first))
    {
        skip("no decodable wallpaper\n");
        return;
    }
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    for (int i = 0; i < 20; i++)
        ok(LiberShell_WallpaperLuma(&tray, &second), "the luminance is read again\n");
    QueryPerformanceCounter(&t1);
    ok(second == first, "the same wallpaper and area give the same luminance: %f %f\n", first, second);
    ok((t1.QuadPart - t0.QuadPart) * 1000 / freq.QuadPart < 20,
       "repeated reads do not decode the wallpaper again: %lld ms\n", (t1.QuadPart - t0.QuadPart) * 1000 / freq.QuadPart);
    ok(LiberShell_WallpaperLuma(&other, &moved) && moved >= 0.0 && moved <= 1.0, "another area is sampled\n");
    ok(LiberShell_WallpaperLuma(&tray, &second) && second == first, "the first area reads the same again\n");
}

static void TestCellRect()
{
    RECT dock = { 400, 1012, 400 + LiberDock_Width(&g_Capsule, 5), 1012 + LIBER_DOCK_HEIGHT }, cell;

    LiberDock_CellRect(&dock, 96, &g_Capsule, LIBER_DOCK_PAD_X, 0, 5, 0, &cell);
    CheckRect(cell, 408, 1018, 456, 1066, "the Start cell");
    LiberDock_CellRect(&dock, 96, &g_Capsule, LIBER_DOCK_PAD_X, 0, 5, 1, &cell);
    CheckRect(cell, 458, 1018, 506, 1066, "the first app cell follows Start");
    LiberDock_CellRect(&dock, 96, &g_Capsule, LIBER_DOCK_PAD_X, 0, 5, 4, &cell);
    ok(cell.right == dock.right - LIBER_DOCK_PAD_X, "the last cell ends at the dock padding: %ld\n", cell.right);
    ok(cell.bottom == dock.bottom - LIBER_DOCK_PAD_Y, "cells are centred vertically: %ld\n", cell.bottom);

    RECT scaled = { 100, 200, 100 + LiberUI::ScaleToDpi(LiberDock_Width(&g_Capsule, 3), 144), 200 + LiberUI::ScaleToDpi(LIBER_DOCK_HEIGHT, 144) };
    LiberDock_CellRect(&scaled, 144, &g_Capsule, LIBER_DOCK_PAD_X, 0, 3, 2, &cell);
    CheckRect(cell, 100 + LiberUI::ScaleToDpi(108, 144), 200 + LiberUI::ScaleToDpi(6, 144), 100 + LiberUI::ScaleToDpi(156, 144),
              200 + LiberUI::ScaleToDpi(54, 144), "an app cell at 150%");
    ok(cell.right <= scaled.right && cell.bottom <= scaled.bottom, "the cell stays inside the dock at 150%%\n");

    LIBER_DOCK_METRICS merged;
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, LIBER_PLACEMENT_TRAY_START, FALSE, &merged);
    LiberDock_CellRect(&dock, 96, &merged, LIBER_DOCK_PAD_X, 0, 5, 0, &cell);
    CheckRect(cell, 408, 1018, 456, 1066, "Start before a tray in the dock");
    LiberDock_CellRect(&dock, 96, &merged, LIBER_DOCK_PAD_X, 250, 5, 1, &cell);
    CheckRect(cell, 708, 1018, 756, 1066, "the first app after the tray block");
}

static void TestTrayInDock()
{
    static const UINT Styles[] = { LIBER_TASKBAR_STYLE_CAPSULE, LIBER_TASKBAR_STYLE_ROUNDED, LIBER_TASKBAR_STYLE_CLASSIC };
    RECT monitor = { 0, 0, 1920, 1080 };

    ok(!LiberDock_TrayReversed(0) && !LiberDock_TrayReversed(LIBER_PLACEMENT_CORNER), "a corner tray reads in order\n");
    ok(LiberDock_TrayReversed(LIBER_PLACEMENT_RTL) && LiberDock_TrayReversed(LIBER_PLACEMENT_RTL | LIBER_PLACEMENT_CORNER),
       "a right-to-left corner tray is mirrored\n");
    ok(LiberDock_TrayReversed(LIBER_PLACEMENT_TRAY_START) &&
           LiberDock_TrayReversed(LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_CORNER),
       "next to Start the tray is reversed, its clock nearest Start\n");
    ok(!LiberDock_TrayReversed(LIBER_PLACEMENT_TRAY_START | LIBER_PLACEMENT_RTL) &&
           !LiberDock_TrayReversed(LIBER_PLACEMENT_ALL),
       "right to left next to Start, the reversed tray is mirrored back\n");

    for (UINT s = 0; s < _countof(Styles); s++)
    {
        for (UINT placement = 0; placement <= LIBER_PLACEMENT_ALL; placement++)
        {
            for (UINT touched = 0; touched < 2; touched++)
            {
                LIBER_DOCK_METRICS metrics;
                LIBER_DOCK_LAYOUT layout;
                RECT apps[4], start, cell;
                BOOL rtl = (placement & LIBER_PLACEMENT_RTL) != 0;
                BOOL merged = (placement & LIBER_PLACEMENT_TRAY_START) != 0;

                LiberDock_Metrics(Styles[s], placement, touched, &metrics);
                LiberDock_Layout(&monitor, 96, 5, 236, &metrics, &layout);
                ok(LiberDock_TrayBlock(&metrics, 5, 236) == layout.TrayBlock &&
                       layout.TrayBlock == (merged ? 236 + 2 * LIBER_DOCK_CELL_GAP + LIBER_DOCK_DIVIDER_WIDTH : 0),
                   "style %u placement %u touched %u: tray block %d\n", Styles[s], placement, touched, layout.TrayBlock);
                for (UINT i = 0; i < 4; i++)
                    LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, i + 1, &apps[i]);
                LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, layout.TrayBlock, 5, 0, &start);
                LONG trayMid = (layout.Tray.left + layout.Tray.right) / 2;
                LONG startMid = (start.left + start.right) / 2;
                LONG beyond = rtl ? layout.Dock.left - 100 : layout.Dock.right + 100;
                ok(LiberDock_DropSlot(apps, 4, startMid, rtl) == 0 &&
                       (!merged || LiberDock_DropSlot(apps, 4, trayMid, rtl) == 0) &&
                       (!merged || LiberDock_DropSlot(apps, 4, (layout.Divider.left + layout.Divider.right) / 2, rtl) == 0) &&
                       LiberDock_DropSlot(apps, 4, beyond, rtl) == 3,
                   "style %u placement %u touched %u: a drag over Start or the tray lands on the first app slot\n",
                   Styles[s], placement, touched);
                if (!merged)
                    continue;
                ok(layout.Tray.left >= layout.Dock.left && layout.Tray.right <= layout.Dock.right &&
                       layout.Tray.top >= layout.Dock.top && layout.Tray.bottom <= layout.Dock.bottom,
                   "style %u placement %u touched %u: the tray is inside the dock\n", Styles[s], placement, touched);
                ok(rtl ? apps[0].right <= layout.Divider.left && layout.Tray.right <= start.left
                       : apps[0].left >= layout.Divider.right && layout.Tray.left >= start.right,
                   "style %u placement %u touched %u: Start, the tray, the divider then the apps in reading order\n",
                   Styles[s], placement, touched);
                LiberDock_CellRect(&layout.Dock, 96, &metrics, layout.CellsLeft, 0, 5, 1, &cell);
                ok(rtl ? cell.left == apps[0].left : cell.left + layout.TrayBlock == apps[0].left,
                   "style %u placement %u touched %u: the apps shift by the tray block after Start\n", Styles[s],
                   placement, touched);
            }
        }
    }
}

static void TestBlurBands()
{
    RECT monitor = { 0, 0, 1920, 1080 }, band;

    LiberDock_BlurBand(&monitor, 96, &g_Capsule, &band);
    CheckRect(band, 0, 1080 - LIBER_TASKBAR_DOCK, 1920, 1080, "one blur band covers the whole reserve");
    LiberDock_BlurBand(&monitor, 144, &g_Capsule, &band);
    CheckRect(band, 0, 1080 - LiberUI::ScaleToDpi(LIBER_TASKBAR_DOCK, 144), 1920, 1080, "the band scales with the DPI");
}

static void TestMenuDismiss()
{
    RECT menu = { 100, 100, 300, 260 };
    POINT inside = { 150, 150 }, outside = { 50, 50 }, edge = { 300, 150 };

    ok(LiberMenu_DismissesOn(WM_LBUTTONDOWN, outside, &menu), "a left click outside closes the menu\n");
    ok(LiberMenu_DismissesOn(WM_RBUTTONDOWN, outside, &menu), "so does a right click\n");
    ok(LiberMenu_DismissesOn(WM_MBUTTONDOWN, outside, &menu) && LiberMenu_DismissesOn(WM_XBUTTONDOWN, outside, &menu),
       "and the middle and extra buttons\n");
    ok(LiberMenu_DismissesOn(WM_NCLBUTTONDOWN, outside, &menu), "a click on a caption outside closes it\n");
    ok(!LiberMenu_DismissesOn(WM_LBUTTONDOWN, inside, &menu), "a click inside is for the menu\n");
    ok(LiberMenu_DismissesOn(WM_LBUTTONDOWN, edge, &menu), "the right edge is outside the menu\n");
    ok(!LiberMenu_DismissesOn(WM_MOUSEMOVE, outside, &menu), "moving outside keeps the menu\n");
    ok(!LiberMenu_DismissesOn(WM_LBUTTONUP, outside, &menu), "a release outside keeps the menu\n");
    ok(!LiberMenu_DismissesOn(WM_MOUSEWHEEL, outside, &menu), "scrolling outside keeps the menu\n");
    ok(LiberMenu_DismissesOn(WM_LBUTTONDOWN, inside, NULL), "without a menu rectangle every click dismisses\n");
}

static void TestStartDefaults()
{
    WCHAR path[MAX_PATH], expected[MAX_PATH];
    LPCWSTR name = NULL;

    ok(LiberStart_DefaultPinRank(L"C:\\Windows\\explorer.exe") == 0, "File Explorer leads the default pins\n");
    ok(LiberStart_DefaultPinRank(L"C:\\Windows\\ImmersiveControlPanel\\SystemSettings.exe") == 1,
       "Settings follows, case-insensitively\n");
    ok(LiberStart_DefaultPinRank(L"control.exe") == 2, "Control Panel is third\n");
    ok(LiberStart_DefaultPinRank(L"C:\\Windows\\system32\\notepad.exe") <
           LiberStart_DefaultPinRank(L"C:\\Windows\\system32\\calc.exe"),
       "the default pins keep their order\n");
    ok(LiberStart_DefaultPinRank(L"C:\\Windows\\system32\\sol.exe") == UINT_MAX, "a game is not a default pin\n");
    ok(LiberStart_DefaultPinRank(L"C:\\Windows\\system32\\notepad.exe.lnk") == UINT_MAX,
       "only the exact file name counts\n");
    ok(LiberStart_DefaultPinRank(L"") == UINT_MAX && LiberStart_DefaultPinRank(NULL) == UINT_MAX,
       "no target, no rank\n");

    ok(LiberStart_SystemApp(0, path, _countof(path), &name) && name && !lstrcmpW(name, L"Settings"),
       "Settings is a built-in Start entry\n");
    ExpandEnvironmentStringsW(L"%SystemRoot%\\ImmersiveControlPanel\\systemsettings.exe", expected, _countof(expected));
    ok(!lstrcmpiW(path, expected), "Settings path %S\n", path);
    ok(LiberStart_SystemApp(1, path, _countof(path), &name) && name && !lstrcmpW(name, L"Control Panel"),
       "Control Panel is a built-in Start entry\n");
    ExpandEnvironmentStringsW(L"%SystemRoot%\\system32\\control.exe", expected, _countof(expected));
    ok(!lstrcmpiW(path, expected), "Control Panel path %S\n", path);
    ok(GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES, "control.exe exists where the entry points\n");
    ok(!LiberStart_SystemApp(2, path, _countof(path), &name), "two built-in entries\n");
    ok(LiberStart_SystemApp(1, path, 4, &name) && path[0] == 0, "a short buffer yields an empty path\n");
    ok(!LiberStart_SystemApp(0, NULL, 0, NULL), "no buffer is rejected\n");
}

static void TestPillWidth()
{
    static const LPCWSTR Labels[] = { L"More", L"All", L"Back", L"WWWW" };

    if (!LiberUI::Startup())
    {
        skip("DirectWrite is not available\n");
        return;
    }
    for (UINT i = 0; i < _countof(Labels); i++)
    {
        CLiberPillButton pill(Labels[i]);
        SIZE available = { 600, 24 };
        SIZE size = pill.Measure(available);
        LONG text = LiberUI::MeasureText(Labels[i], LIBER_TYPE_CAPTION, 0.0f).cx;
        ok(text > 0, "%S measures a width\n", Labels[i]);
        ok(size.cx - 38 >= text, "%S fits its pill: %ld text in %ld\n", Labels[i], text, size.cx - 38);
        ok(size.cx - 38 <= text + 2, "%S pill hugs its text: %ld for %ld\n", Labels[i], size.cx - 38, text);
        ok(size.cy == 24, "%S pill is 24 high\n", Labels[i]);
    }
    ok(LiberUI::MeasureText(L"WWWW", LIBER_TYPE_CAPTION, 0.0f).cx >
           LiberUI::MeasureText(L"iiii", LIBER_TYPE_CAPTION, 0.0f).cx,
       "measurement follows the glyphs, not the character count\n");
    CLiberPillButton narrow(L"More");
    SIZE tight = { 30, 24 };
    ok(narrow.Measure(tight).cx == 30, "a pill never exceeds the space it is given\n");
    LiberUI::Shutdown();
}

static void TestLumaGrid(void)
{
    static DWORD pixels[128 * 72];
    static float grid[LIBER_LUMA_GRID_W * LIBER_LUMA_GRID_H];
    SIZE image = { 128, 72 };
    RECT left = { 0, 0, 64, 72 }, right = { 64, 0, 128, 72 }, all = { 0, 0, 128, 72 }, empty = { 10, 10, 10, 20 };
    double luma = -1.0;

    for (UINT y = 0; y < 72; y++)
        for (UINT x = 0; x < 128; x++)
            pixels[y * 128 + x] = x < 64 ? 0xFF000000 : 0xFFFFFFFF;
    LiberShell_BuildLumaGrid(pixels, 128, 72, grid);
    ok(grid[0] == 0.0f && grid[LIBER_LUMA_GRID_W - 1] > 0.99f, "the grid follows the image: %f %f\n", grid[0],
       grid[LIBER_LUMA_GRID_W - 1]);
    ok(LiberShell_GridLuma(grid, image, &left, &luma) && luma < 0.01, "the black half reads dark: %f\n", luma);
    ok(LiberShell_GridLuma(grid, image, &right, &luma) && luma > 0.99, "the white half reads bright: %f\n", luma);
    ok(LiberShell_GridLuma(grid, image, &all, &luma) && fabs(luma - 0.5) < 0.01, "the whole image is grey: %f\n",
       luma);
    ok(!LiberShell_GridLuma(grid, image, &empty, &luma), "an empty area has no luminance\n");
    SIZE none = { 0, 0 };
    ok(!LiberShell_GridLuma(grid, none, &all, &luma), "an image without size has no luminance\n");

    LiberShell_BuildLumaGrid(pixels, 3, 2, grid);
    ok(grid[LIBER_LUMA_GRID_W * LIBER_LUMA_GRID_H - 1] >= 0.0f, "a tiny image still fills every cell\n");
}

static void TestBackdropLuma(void)
{
    static float grid[LIBER_LUMA_GRID_W * LIBER_LUMA_GRID_H];
    SIZE image = { 1280, 720 }, screen = { 1280, 720 };
    RECT surface = { 100, 100, 300, 200 }, empty = { 5, 5, 5, 5 };
    RECT cover = { 0, 0, 1280, 720 }, half = { 0, 0, 200, 720 };
    double luma = -1.0;

    for (UINT i = 0; i < _countof(grid); i++)
        grid[i] = 0.8f;
    ok(LiberShell_BackdropLumaAt(grid, image, LIBER_WALLPAPER_FILL, screen, &surface, NULL, 0, 0.1, 0.0, &luma) &&
           fabs(luma - 0.8) < 1e-6,
       "the wallpaper alone gives its luminance: %f\n", luma);
    ok(LiberShell_BackdropLumaAt(grid, image, LIBER_WALLPAPER_FILL, screen, &surface, &cover, 1, 0.1, 0.0, &luma) &&
           fabs(luma - 0.1) < 1e-6,
       "a window covering the surface gives the window's luminance: %f\n", luma);
    ok(LiberShell_BackdropLumaAt(grid, image, LIBER_WALLPAPER_FILL, screen, &surface, &half, 1, 0.0, 0.0, &luma) &&
           fabs(luma - 0.4) < 1e-6,
       "a window over half the surface averages both: %f\n", luma);
    ok(LiberShell_BackdropLumaAt(grid, image, LIBER_WALLPAPER_FILL, screen, &surface, NULL, 0, 0.1, 0.5, &luma) &&
           fabs(luma - 0.4) < 1e-6,
       "the dark-mode dim darkens only the wallpaper: %f\n", luma);
    ok(LiberShell_BackdropLumaAt(grid, image, LIBER_WALLPAPER_FILL, screen, &surface, &cover, 1, 0.3, 0.5, &luma) &&
           fabs(luma - 0.3) < 1e-6,
       "windows are not dimmed: %f\n", luma);
    ok(!LiberShell_BackdropLumaAt(grid, image, LIBER_WALLPAPER_FILL, screen, &empty, NULL, 0, 0.1, 0.0, &luma),
       "an empty surface has no backdrop\n");
    ok(!LiberShell_BackdropLumaAt(NULL, image, LIBER_WALLPAPER_FILL, screen, &surface, NULL, 0, 0.1, 0.0, &luma),
       "no wallpaper and no window gives no backdrop\n");
    ok(LiberShell_BackdropLumaAt(NULL, image, LIBER_WALLPAPER_FILL, screen, &surface, &cover, 1, 0.2, 0.0, &luma) &&
           fabs(luma - 0.2) < 1e-6,
       "windows alone still give a backdrop: %f\n", luma);
}

static void TestAccentChoice(void)
{
    LiberUI::PaletteResult palette;
    LiberUI::Accent accent, azure = LiberUI::AccentPreset(LIBER_ACCENT_AZURE);

    accent = LiberShell_ResolveAccent(LIBER_ACCENT_AMBER, NULL);
    ok(accent.H == LiberUI::AccentPreset(LIBER_ACCENT_AMBER).H, "a preset is used as chosen: %f\n", accent.H);
    ZeroMemory(&palette, sizeof(palette));
    palette.Count = 1;
    palette.Candidates[0].AccentColor = LiberUI::AccentFromWallpaper(150.0, 0.12);
    accent = LiberShell_ResolveAccent(LIBER_ACCENT_FOLLOW, &palette);
    ok(accent.H == 150.0 && accent.C == palette.Candidates[0].AccentColor.C,
       "following the wallpaper uses its first candidate: %f %f\n", accent.H, accent.C);
    accent = LiberShell_ResolveAccent(LIBER_ACCENT_TEAL, &palette);
    ok(accent.H == LiberUI::AccentPreset(LIBER_ACCENT_TEAL).H, "a preset wins over the wallpaper\n");
    palette.Count = 0;
    accent = LiberShell_ResolveAccent(LIBER_ACCENT_FOLLOW, &palette);
    ok(accent.H == azure.H && accent.C == azure.C, "a wallpaper without colors falls back to azure\n");
    accent = LiberShell_ResolveAccent(LIBER_ACCENT_FOLLOW, NULL);
    ok(accent.H == azure.H, "no wallpaper falls back to azure\n");
    accent = LiberShell_ResolveAccent(LIBER_ACCENT_PRESET_COUNT, NULL);
    ok(accent.H == azure.H, "an unknown choice is treated as following a missing wallpaper\n");

    HKEY key;
    SAVED_VALUE saved;
    BOOL created;

    if (!OpenTestKey(LIBER_DESIGN_KEY, &key, &created))
    {
        skip("cannot open the design key\n");
        return;
    }
    if (!SaveValue(key, L"Accent", &saved))
    {
        CloseTestKey(LIBER_DESIGN_KEY, key, created);
        skip("cannot save the accent\n");
        return;
    }
    RegDeleteValueW(key, L"Accent");
    ok(LiberExperience_Accent() == LIBER_ACCENT_FOLLOW, "the accent follows the wallpaper by default\n");
    DWORD value = LIBER_ACCENT_GREEN;
    RegSetValueExW(key, L"Accent", 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    ok(LiberExperience_Accent() == LIBER_ACCENT_GREEN, "a stored preset is read back\n");
    RestoreValue(key, L"Accent", &saved);
    CloseTestKey(LIBER_DESIGN_KEY, key, created);
}

static void TestPreviewHelpers()
{
    WCHAR name[64];
    SIZE limit = { LIBER_PREVIEW_THUMB_W, LIBER_PREVIEW_THUMB_H }, size;
    SIZE wide = { 1920, 1080 }, tall = { 600, 1200 }, none = { 0, 0 };

    LiberDock_AppName(L"C:\\Users\\tester\\Desktop\\Notepad.lnk", name, _countof(name));
    ok(!wcscmp(name, L"Notepad"), "a shortcut is named after its file: %S\n", name);
    LiberDock_AppName(L"C:/Apps/my.tool.exe", name, _countof(name));
    ok(!wcscmp(name, L"my.tool"), "only the last extension is dropped: %S\n", name);
    LiberDock_AppName(L"", name, _countof(name));
    ok(name[0] == 0, "no path, no name\n");
    LiberDock_AppName(NULL, name, _countof(name));
    ok(name[0] == 0, "a NULL path gives no name\n");

    size = LiberDock_FitThumbnail(wide, limit);
    ok(size.cx == 200 && size.cy == 112, "a wide window fills the width: %ld x %ld\n", size.cx, size.cy);
    size = LiberDock_FitThumbnail(tall, limit);
    ok(size.cx == 60 && size.cy == 120, "a tall window fills the height: %ld x %ld\n", size.cx, size.cy);
    size = LiberDock_FitThumbnail(none, limit);
    ok(size.cx == 0 && size.cy == 0, "an empty window has no thumbnail\n");
    SIZE thin = { 4000, 1 };
    size = LiberDock_FitThumbnail(thin, limit);
    ok(size.cx == 200 && size.cy == 1, "a sliver keeps at least one pixel\n");
}

static void TestDockOrder()
{
    LPCWSTR order[] = { L"C:\\Apps\\Paint.exe", L"C:\\Apps\\Notepad.exe" };
    LPCWSTR keys[] = { L"c:\\apps\\notepad.exe", L"C:\\Apps\\Calc.exe", L"", L"C:\\Apps\\Paint.exe" };
    LPCWSTR merged[8];
    UINT permutation[4];

    UINT count = LiberDock_MergeOrder(order, 2, keys, 4, merged, 8);
    ok(count == 3 && !lstrcmpW(merged[0], order[0]) && !lstrcmpW(merged[1], order[1]) &&
           !lstrcmpW(merged[2], L"C:\\Apps\\Calc.exe"),
       "known apps keep their place, a new one goes last, empty and duplicate keys are skipped: %u\n", count);
    ok(LiberDock_MergeOrder(order, 2, keys, 4, merged, 2) == 2, "the merge stops at the limit\n");

    LiberDock_SortByOrder(keys, 4, merged, 3, permutation);
    ok(permutation[0] == 3 && permutation[1] == 0 && permutation[2] == 1 && permutation[3] == 2,
       "entries follow the order, an unknown one stays last: %u %u %u %u\n", permutation[0], permutation[1],
       permutation[2], permutation[3]);
    LiberDock_SortByOrder(keys, 4, NULL, 0, permutation);
    ok(permutation[0] == 0 && permutation[1] == 1 && permutation[2] == 2 && permutation[3] == 3,
       "without an order the enumeration order is kept\n");

    LPCWSTR moved[] = { L"C:\\Apps\\Notepad.exe", L"C:\\Apps\\Paint.exe" };
    count = LiberDock_MergeOrder(moved, 2, merged, 3, merged + 4, 4);
    ok(count == 3 && !lstrcmpW(merged[4], moved[0]) && !lstrcmpW(merged[5], moved[1]) &&
           !lstrcmpW(merged[6], L"C:\\Apps\\Calc.exe"),
       "a dragged order goes first and closed apps keep their place after it\n");

    RECT cells[3] = { { 0, 0, 48, 48 }, { 50, 0, 98, 48 }, { 100, 0, 148, 48 } };
    ok(LiberDock_DropSlot(cells, 3, -20, FALSE) == 0 && LiberDock_DropSlot(cells, 3, 23, FALSE) == 0 &&
           LiberDock_DropSlot(cells, 3, 24, FALSE) == 1 && LiberDock_DropSlot(cells, 3, 130, FALSE) == 2 &&
           LiberDock_DropSlot(cells, 3, 900, FALSE) == 2,
       "a drag lands on the cell whose center it has not passed\n");
    RECT mirrored[3] = { { 100, 0, 148, 48 }, { 50, 0, 98, 48 }, { 0, 0, 48, 48 } };
    ok(LiberDock_DropSlot(mirrored, 3, 900, TRUE) == 0 && LiberDock_DropSlot(mirrored, 3, 125, TRUE) == 0 &&
           LiberDock_DropSlot(mirrored, 3, 124, TRUE) == 1 && LiberDock_DropSlot(mirrored, 3, 20, TRUE) == 2 &&
           LiberDock_DropSlot(mirrored, 3, -20, TRUE) == 2,
       "right to left, a drag moving left lands on the cell whose center it has not passed\n");
}

START_TEST(Dock)
{
    TestDockOrder();
    LiberDock_Metrics(LIBER_TASKBAR_STYLE_CAPSULE, 0, FALSE, &g_Capsule);
    TestStyles();
    TestLumaGrid();
    TestPreviewHelpers();
    TestAccentChoice();
    TestBackdropLuma();
    ok(LiberShell_DimShade(0xFF10171E) == RGB(0x10, 0x17, 0x1E), "the dim shade is the surface base color\n");
    TestPillWidth();
    TestStartDefaults();
    TestMenuDismiss();
    TestBlurBands();
    TestCellRect();
    TestTrayInDock();
    TestWallpaperCache();
    TestStartSearch();
    TestDesignValues();
    TestLayout();
    TestWorkArea();
    TestFlyoutOrigin();
    TestStack();
    TestPlacement();
    TestPlacementMirror();
    TestFit();
    TestKeepIcon();
    TestPlacementFlyouts();
    TestRecentHelpers();
    TestCalendarGrid();
    TestWallpaperMapping();
    TestMenuOrigin();
    TestStartPins();
    TestTaskWindows();
    TestExperience();
    TestStartGrid();
    TestStartDesignValues();
}
