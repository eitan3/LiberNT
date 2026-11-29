/*
 * PROJECT:     LiberNT Explorer - Unit-tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test the staged Liber design values of the Settings page and what applying them notifies
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#include <windows.h>
#include <shlwapi.h>

#include "liberdesign.h"

#define TEST_KEY L"Software\\LiberNT\\Tests\\LiberDesign"

static HKEY OpenTestKey(void)
{
    HKEY key = NULL;

    SHDeleteKeyW(HKEY_CURRENT_USER, TEST_KEY);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, TEST_KEY, 0, NULL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &key, NULL) !=
        ERROR_SUCCESS)
    {
        return NULL;
    }
    return key;
}

static void SetDword(HKEY key, LPCWSTR value, DWORD data)
{
    RegSetValueExW(key, value, 0, REG_DWORD, (const BYTE *)&data, sizeof(data));
}

static BOOL HasValue(HKEY key, LPCWSTR value)
{
    return RegQueryValueExW(key, value, NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
}

static void CheckDefaults(const LIBER_DESIGN &design, const char *what)
{
    ok(design.Experience == 1, "%s: experience %lu\n", what, design.Experience);
    ok(design.SurfaceTint == 2, "%s: tint %lu\n", what, design.SurfaceTint);
    ok(design.Accent == LIBER_DESIGN_ACCENT_FOLLOW, "%s: accent %lu\n", what, design.Accent);
    ok(design.TaskbarStyle == 2, "%s: taskbar style %lu\n", what, design.TaskbarStyle);
    ok(design.TaskbarAlignment == 1, "%s: alignment %lu\n", what, design.TaskbarAlignment);
    ok(design.WallpaperDim == 0, "%s: dim %lu\n", what, design.WallpaperDim);
    ok(design.Widgets == 1, "%s: widgets %lu\n", what, design.Widgets);
    ok(design.Direction == 0, "%s: direction %lu\n", what, design.Direction);
    ok(design.TrayPosition == 0, "%s: tray position %lu\n", what, design.TrayPosition);
    ok(design.StartColumns == 6 && design.StartRows == 3, "%s: start grid %lux%lu\n", what, design.StartColumns,
       design.StartRows);
    ok(design.StartStyle == LIBER_DESIGN_START_CLASSIC, "%s: start style %lu\n", what, design.StartStyle);
    ok(design.UiFont[0] == 0, "%s: font %ls\n", what, design.UiFont);
}

static void TestLoad(HKEY key)
{
    LIBER_DESIGN design;

    FillMemory(&design, sizeof(design), 0xA5);
    LiberDesign_Load(NULL, &design);
    CheckDefaults(design, "no key");
    LiberDesign_Load(key, &design);
    CheckDefaults(design, "empty key");

    SetDword(key, L"Experience", 1);
    SetDword(key, L"SurfaceTint", 2);
    SetDword(key, L"Accent", 9);
    SetDword(key, L"TaskbarStyle", 2);
    SetDword(key, L"TaskbarAlignment", 1);
    SetDword(key, L"WallpaperDim", 1);
    SetDword(key, L"Widgets", 0);
    SetDword(key, L"Direction", 1);
    SetDword(key, L"TrayPosition", 1);
    SetDword(key, L"StartColumns", 8);
    SetDword(key, L"StartRows", 5);
    SetDword(key, L"StartStyle", 1);
    RegSetValueExW(key, L"UiFont", 0, REG_SZ, (const BYTE *)L"Verdana", sizeof(L"Verdana"));
    LiberDesign_Load(key, &design);
    ok(design.Experience == 1 && design.SurfaceTint == 2 && design.Accent == 9 && design.TaskbarStyle == 2 &&
       design.TaskbarAlignment == 1 && design.WallpaperDim == 1 && design.Widgets == 0 && design.Direction == 1 &&
       design.TrayPosition == 1,
       "stored values are read back\n");
    ok(!wcscmp(design.UiFont, L"Verdana"), "font %ls\n", design.UiFont);
    ok(design.StartColumns == 8 && design.StartRows == 5 && design.StartStyle == LIBER_DESIGN_START_CLASSIC,
       "the largest start grid and the classic style are read back\n");
    SetDword(key, L"StartColumns", 4);
    SetDword(key, L"StartRows", 2);
    SetDword(key, L"StartStyle", 0);
    LiberDesign_Load(key, &design);
    ok(design.StartColumns == 4 && design.StartRows == 2 && design.StartStyle == LIBER_DESIGN_START_LIBER,
       "the smallest start grid and the Liber style are read back\n");

    SetDword(key, L"Experience", 7);
    SetDword(key, L"SurfaceTint", 3);
    SetDword(key, L"Accent", LIBER_DESIGN_ACCENT_PRESETS);
    SetDword(key, L"TaskbarStyle", 3);
    SetDword(key, L"TaskbarAlignment", 2);
    SetDword(key, L"WallpaperDim", 2);
    SetDword(key, L"Widgets", 5);
    SetDword(key, L"Direction", 2);
    SetDword(key, L"TrayPosition", 0xFFFFFFFF);
    SetDword(key, L"StartColumns", 3);
    SetDword(key, L"StartRows", 6);
    SetDword(key, L"StartStyle", 2);
    RegSetValueExW(key, L"UiFont", 0, REG_SZ,
                   (const BYTE *)L"ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ", sizeof(L"ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ"));
    LiberDesign_Load(key, &design);
    ok(design.Experience == 0, "unknown experience means Classic, got %lu\n", design.Experience);
    ok(design.SurfaceTint == 2, "unknown tint means Vivid, got %lu\n", design.SurfaceTint);
    ok(design.Accent == LIBER_DESIGN_ACCENT_FOLLOW, "unknown accent follows the wallpaper, got %lu\n", design.Accent);
    ok(design.TaskbarStyle == 2, "unknown taskbar style means the classic taskbar, got %lu\n", design.TaskbarStyle);
    ok(design.TaskbarAlignment == 1, "unknown alignment means the corner, got %lu\n", design.TaskbarAlignment);
    ok(design.WallpaperDim == 0, "unknown dim means neutral, got %lu\n", design.WallpaperDim);
    ok(design.Widgets == 1, "any nonzero widgets value means on, got %lu\n", design.Widgets);
    ok(design.Direction == 0, "unknown direction means left to right, got %lu\n", design.Direction);
    ok(design.TrayPosition == 0, "unknown tray position means the corner, got %lu\n", design.TrayPosition);
    ok(design.StartColumns == 6, "too few columns mean the default, got %lu\n", design.StartColumns);
    ok(design.StartRows == 3, "too many rows mean the default, got %lu\n", design.StartRows);
    ok(design.StartStyle == LIBER_DESIGN_START_CLASSIC, "unknown start style means classic, got %lu\n", design.StartStyle);
    ok(design.UiFont[0] == 0, "a font name longer than a face name is refused, got %ls\n", design.UiFont);

    SetDword(key, L"StartColumns", 9);
    SetDword(key, L"StartRows", 1);
    LiberDesign_Load(key, &design);
    ok(design.StartColumns == 6 && design.StartRows == 3,
       "a grid just outside the range means the default, got %lux%lu\n", design.StartColumns, design.StartRows);

    RegSetValueExW(key, L"Experience", 0, REG_SZ, (const BYTE *)L"1", sizeof(L"1"));
    SetDword(key, L"UiFont", 1);
    LiberDesign_Load(key, &design);
    ok(design.Experience == 1, "a string experience means the default\n");
    ok(design.UiFont[0] == 0, "a DWORD font means the default font\n");
}

static void TestChanges(void)
{
    LIBER_DESIGN stored, pending;

    LiberDesign_Load(NULL, &stored);
    pending = stored;
    ok(LiberDesign_Changes(&stored, &pending) == 0, "nothing changed\n");
    pending.Experience = 0;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_EXPERIENCE, "experience\n");
    pending = stored;
    pending.SurfaceTint = 1;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_TINT, "tint\n");
    pending = stored;
    pending.Accent = 0;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_ACCENT, "accent\n");
    pending = stored;
    pending.TaskbarStyle = 1;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_TASKBAR, "taskbar style\n");
    pending = stored;
    pending.TaskbarAlignment = 0;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_ALIGNMENT, "alignment\n");
    pending = stored;
    pending.WallpaperDim = 1;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_DIM, "dim\n");
    pending = stored;
    pending.Widgets = 0;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_WIDGETS, "widgets\n");
    pending = stored;
    pending.Direction = 1;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_DIRECTION, "direction\n");
    pending = stored;
    pending.TrayPosition = 1;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_TRAY, "tray position\n");
    pending = stored;
    pending.StartColumns = 8;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_START_COLUMNS, "start columns\n");
    pending = stored;
    pending.StartRows = 5;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_START_ROWS, "start rows\n");
    pending = stored;
    pending.StartStyle = LIBER_DESIGN_START_LIBER;
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_START_STYLE, "start style\n");
    pending = stored;
    wcscpy(pending.UiFont, L"Verdana");
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_FONT, "font\n");
    wcscpy(stored.UiFont, L"VERDANA");
    ok(LiberDesign_Changes(&stored, &pending) == 0, "font names compare without case\n");
    pending.Experience = 0;
    pending.Widgets = 0;
    ok(LiberDesign_Changes(&stored, &pending) == (LIBER_DESIGN_CHANGE_EXPERIENCE | LIBER_DESIGN_CHANGE_WIDGETS),
       "several changes\n");
}

static void TestNotifications(void)
{
    static const struct
    {
        UINT Changes;
        UINT Notify;
    } Cases[] =
    {
        { 0, 0 },
        { LIBER_DESIGN_CHANGE_EXPERIENCE, LIBER_DESIGN_NOTIFY_EXPERIENCE | LIBER_DESIGN_NOTIFY_COMPOSITOR },
        { LIBER_DESIGN_CHANGE_TINT, LIBER_DESIGN_NOTIFY_COLORS | LIBER_DESIGN_NOTIFY_COMPOSITOR },
        { LIBER_DESIGN_CHANGE_ACCENT, LIBER_DESIGN_NOTIFY_COLORS | LIBER_DESIGN_NOTIFY_COMPOSITOR },
        { LIBER_DESIGN_CHANGE_DIM, LIBER_DESIGN_NOTIFY_COLORS | LIBER_DESIGN_NOTIFY_COMPOSITOR },
        { LIBER_DESIGN_CHANGE_FONT, LIBER_DESIGN_NOTIFY_COLORS },
        { LIBER_DESIGN_CHANGE_TASKBAR, LIBER_DESIGN_NOTIFY_TASKBAR },
        { LIBER_DESIGN_CHANGE_ALIGNMENT, LIBER_DESIGN_NOTIFY_TASKBAR },
        { LIBER_DESIGN_CHANGE_WIDGETS, LIBER_DESIGN_NOTIFY_WIDGETS },
        { LIBER_DESIGN_CHANGE_DIRECTION,
          LIBER_DESIGN_NOTIFY_TASKBAR | LIBER_DESIGN_NOTIFY_WIDGETS | LIBER_DESIGN_NOTIFY_START },
        { LIBER_DESIGN_CHANGE_TRAY, LIBER_DESIGN_NOTIFY_TASKBAR },
        { LIBER_DESIGN_CHANGE_START_COLUMNS, LIBER_DESIGN_NOTIFY_START },
        { LIBER_DESIGN_CHANGE_START_ROWS, LIBER_DESIGN_NOTIFY_START },
        { LIBER_DESIGN_CHANGE_START_STYLE, LIBER_DESIGN_NOTIFY_START },
        { LIBER_DESIGN_CHANGE_START_COLUMNS | LIBER_DESIGN_CHANGE_START_ROWS, LIBER_DESIGN_NOTIFY_START },
        { LIBER_DESIGN_CHANGE_ALL, LIBER_DESIGN_NOTIFY_EXPERIENCE | LIBER_DESIGN_NOTIFY_COLORS |
                                   LIBER_DESIGN_NOTIFY_TASKBAR | LIBER_DESIGN_NOTIFY_WIDGETS |
                                   LIBER_DESIGN_NOTIFY_COMPOSITOR | LIBER_DESIGN_NOTIFY_START },
    };

    for (UINT i = 0; i < _countof(Cases); i++)
    {
        UINT notify = LiberDesign_Notifications(Cases[i].Changes);
        ok(notify == Cases[i].Notify, "changes 0x%x notify 0x%x, expected 0x%x\n", Cases[i].Changes, notify,
           Cases[i].Notify);
    }
}

static void TestStore(HKEY key)
{
    LIBER_DESIGN stored, pending, loaded;

    SHDeleteKeyW(HKEY_CURRENT_USER, TEST_KEY);
    RegCloseKey(key);
    key = OpenTestKey();
    if (!key)
    {
        skip("cannot recreate the test key\n");
        return;
    }
    LiberDesign_Load(key, &stored);
    pending = stored;
    pending.Experience = 1;
    pending.Accent = 3;
    pending.Widgets = 0;
    wcscpy(pending.UiFont, L"Verdana");
    ok(LiberDesign_Store(key, &pending, LIBER_DESIGN_CHANGE_EXPERIENCE | LIBER_DESIGN_CHANGE_FONT) == ERROR_SUCCESS,
       "store\n");
    ok(HasValue(key, L"Experience") && HasValue(key, L"UiFont"), "the changed values are written\n");
    ok(!HasValue(key, L"Accent") && !HasValue(key, L"Widgets") && !HasValue(key, L"SurfaceTint") &&
       !HasValue(key, L"TaskbarStyle") && !HasValue(key, L"TaskbarAlignment") && !HasValue(key, L"WallpaperDim") &&
       !HasValue(key, L"Direction") && !HasValue(key, L"TrayPosition") && !HasValue(key, L"StartColumns") &&
       !HasValue(key, L"StartRows") && !HasValue(key, L"StartStyle"),
       "the unchanged values are left alone\n");
    LiberDesign_Load(key, &loaded);
    ok(LiberDesign_Changes(&loaded, &pending) == (LIBER_DESIGN_CHANGE_ACCENT | LIBER_DESIGN_CHANGE_WIDGETS),
       "only the unstored changes are still pending, got 0x%x\n", LiberDesign_Changes(&loaded, &pending));

    pending.Direction = 1;
    pending.TrayPosition = 1;
    pending.StartColumns = 4;
    pending.StartRows = 5;
    pending.StartStyle = LIBER_DESIGN_START_CLASSIC;
    ok(LiberDesign_Store(key, &pending, LIBER_DESIGN_CHANGE_ALL) == ERROR_SUCCESS, "store all\n");
    LiberDesign_Load(key, &loaded);
    ok(LiberDesign_Changes(&loaded, &pending) == 0 && loaded.Direction == 1 && loaded.TrayPosition == 1,
       "everything was stored\n");
    ok(loaded.StartColumns == 4 && loaded.StartRows == 5 && loaded.StartStyle == LIBER_DESIGN_START_CLASSIC,
       "the start grid and style were stored, got %lux%lu style %lu\n", loaded.StartColumns, loaded.StartRows,
       loaded.StartStyle);
    pending.UiFont[0] = 0;
    ok(LiberDesign_Store(key, &pending, LIBER_DESIGN_CHANGE_FONT) == ERROR_SUCCESS, "store the default font\n");
    LiberDesign_Load(key, &loaded);
    ok(loaded.UiFont[0] == 0, "the default font is an empty name, got %ls\n", loaded.UiFont);
    RegCloseKey(key);
}

static void TestRebase(void)
{
    LIBER_DESIGN base, stored, pending;

    LiberDesign_Load(NULL, &base);
    pending = base;
    pending.Experience = 0;
    wcscpy(pending.UiFont, L"Verdana");
    stored = base;
    stored.Widgets = 0;
    stored.SurfaceTint = 1;
    stored.TrayPosition = 1;
    pending.Direction = 1;
    pending.StartColumns = 8;
    stored.StartRows = 5;
    stored.StartStyle = LIBER_DESIGN_START_LIBER;
    wcscpy(stored.UiFont, L"Tahoma");
    LiberDesign_Rebase(&base, &stored, &pending);
    ok(pending.Experience == 0, "an edited value stays pending\n");
    ok(!wcscmp(pending.UiFont, L"Verdana"), "an edited font stays pending, got %ls\n", pending.UiFont);
    ok(pending.Direction == 1, "an edited direction stays pending\n");
    ok(pending.StartColumns == 8, "edited start columns stay pending\n");
    ok(pending.Widgets == 0 && pending.SurfaceTint == 1 && pending.TrayPosition == 1 && pending.StartRows == 5 &&
       pending.StartStyle == LIBER_DESIGN_START_LIBER,
       "values the page did not edit follow the stored ones\n");
    ok(LiberDesign_Changes(&stored, &pending) == (LIBER_DESIGN_CHANGE_EXPERIENCE | LIBER_DESIGN_CHANGE_FONT |
                                                  LIBER_DESIGN_CHANGE_DIRECTION | LIBER_DESIGN_CHANGE_START_COLUMNS),
       "only the edits are pending, got 0x%x\n", LiberDesign_Changes(&stored, &pending));

    base = stored;
    stored.Experience = 0;
    stored.Direction = 1;
    stored.StartColumns = 8;
    LiberDesign_Rebase(&base, &stored, &pending);
    ok(LiberDesign_Changes(&stored, &pending) == LIBER_DESIGN_CHANGE_FONT,
       "an edit that is now stored is no longer pending, got 0x%x\n", LiberDesign_Changes(&stored, &pending));
}

START_TEST(LiberDesign)
{
    HKEY key = OpenTestKey();

    TestChanges();
    TestNotifications();
    TestRebase();
    if (!key)
    {
        skip("cannot create the test key\n");
        return;
    }
    TestLoad(key);
    TestStore(key);
    SHDeleteKeyW(HKEY_CURRENT_USER, TEST_KEY);
}
