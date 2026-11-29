/*
 * PROJECT:     LiberNT Explorer - Unit-tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Pin the Start menu program tree and path rules shared by the Start menus
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "precomp.h"

#include <apitest.h>

#include "startmodel.h"

HINSTANCE hExplorerInstance;

BOOL GetAdvancedBool(IN LPCWSTR pszValueName, IN BOOL bDefaultValue)
{
    UNREFERENCED_PARAMETER(pszValueName);
    return bDefaultValue;
}

static SM2ITEM *Item(SM2ITEM *pParent, LPCWSTR pszName, BOOL bFolder)
{
    SM2ITEM *p = new SM2ITEM();
    p->szName = pszName;
    p->szPath = CStringW(L"C:\\Start\\") + pszName;
    p->bFolder = bFolder;
    pParent->Children.Add(p);
    return p;
}

static void TestTree()
{
    SM2ITEM root;
    SM2ITEM *tools = Item(&root, L"Tools", TRUE);
    Item(&root, L"zeta", FALSE);
    Item(&root, L"Alpha", FALSE);
    Item(tools, L"Paint", FALSE);
    Item(tools, L"Calc", FALSE);
    SM2ITEM *games = Item(&root, L"Games", TRUE);
    Item(games, L"Chess", FALSE);

    SM2SortTree(&root);
    ok(!wcscmp(root.Children[0]->szName, L"Alpha") && !wcscmp(root.Children[1]->szName, L"zeta"),
       "files sort first, case-insensitively: %ls %ls\n", (LPCWSTR)root.Children[0]->szName,
       (LPCWSTR)root.Children[1]->szName);
    ok(!wcscmp(root.Children[2]->szName, L"Games") && !wcscmp(root.Children[3]->szName, L"Tools"),
       "folders sort after files\n");
    ok(!wcscmp(tools->Children[0]->szName, L"Calc"), "subfolders are sorted too\n");

    ok(SM2FindChild(&root, L"TOOLS", TRUE) == tools, "find is case-insensitive\n");
    ok(SM2FindChild(&root, L"Tools", FALSE) == NULL, "find matches the folder flag\n");
    ok(SM2FindChild(&root, L"Missing", FALSE) == NULL, "missing child\n");

    CAtlArray<SM2ITEM*> flat;
    SM2FlattenTree(&root, flat);
    ok(flat.GetCount() == 5, "flattened %u items\n", (UINT)flat.GetCount());
    BOOL noFolders = TRUE;
    for (SIZE_T i = 0; i < flat.GetCount(); i++)
        noFolders = noFolders && !flat[i]->bFolder;
    ok(noFolders, "flattened list has no folders\n");
    ok(!wcscmp(flat[0]->szName, L"Alpha") && !wcscmp(flat[2]->szName, L"Chess") && !wcscmp(flat[4]->szName, L"Paint"),
       "flattened order follows the tree\n");

    root.Clear();
    ok(root.Children.GetCount() == 0 && !root.bExpanded, "Clear empties the tree\n");
}

static void TestVisibleTree()
{
    SM2ITEM root;
    SM2ITEM *tools = Item(&root, L"Tools", TRUE);
    SM2ITEM *system = Item(tools, L"System", TRUE);
    Item(&root, L"Notepad", FALSE);
    Item(tools, L"Paint", FALSE);
    Item(system, L"Disk Cleanup", FALSE);
    Item(&root, L"Empty", TRUE);
    CAtlArray<SM2ITEM*> vis;
    CAtlArray<int> depth;

    SM2SortTree(&root);
    SM2BuildVisibleTree(&root, 0, vis, depth);
    ok(vis.GetCount() == 3 && depth.GetCount() == 3, "collapsed tree shows %u root rows\n", (UINT)vis.GetCount());
    ok(vis.GetCount() == 3 && !wcscmp(vis[0]->szName, L"Notepad") && !wcscmp(vis[1]->szName, L"Empty") &&
       !wcscmp(vis[2]->szName, L"Tools"), "root rows keep the tree order, items before folders\n");
    ok(depth.GetCount() == 3 && depth[0] == 0 && depth[1] == 0 && depth[2] == 0, "root rows have depth 0\n");

    system->bExpanded = TRUE;
    vis.SetCount(0);
    depth.SetCount(0);
    SM2BuildVisibleTree(&root, 0, vis, depth);
    ok(vis.GetCount() == 3, "an expanded folder inside a collapsed one stays hidden: %u rows\n", (UINT)vis.GetCount());

    tools->bExpanded = TRUE;
    vis.SetCount(0);
    depth.SetCount(0);
    SM2BuildVisibleTree(&root, 0, vis, depth);
    ok(vis.GetCount() == 6 && depth.GetCount() == 6, "expanded tree shows %u rows\n", (UINT)vis.GetCount());
    if (vis.GetCount() == 6 && depth.GetCount() == 6)
    {
        ok(vis[2] == tools && depth[2] == 0, "the expanded folder keeps its row\n");
        ok(!wcscmp(vis[3]->szName, L"Paint") && depth[3] == 1, "its items follow it one level deeper\n");
        ok(vis[4] == system && depth[4] == 1, "its subfolder follows its items\n");
        ok(!wcscmp(vis[5]->szName, L"Disk Cleanup") && depth[5] == 2, "a nested expanded folder goes two deep\n");
    }

    system->bExpanded = FALSE;
    vis.SetCount(0);
    depth.SetCount(0);
    SM2BuildVisibleTree(&root, 0, vis, depth);
    ok(vis.GetCount() == 5 && vis[4] == system, "collapsing a subfolder hides only its rows\n");

    SM2BuildVisibleTree(tools, 3, vis, depth);
    ok(vis.GetCount() == 7 && depth.GetCount() == 7 && vis[0] == root.Children[0] && depth[5] == 3 && depth[6] == 3,
       "rows are appended at the given depth\n");

    root.Clear();
    vis.SetCount(0);
    depth.SetCount(0);
    SM2BuildVisibleTree(&root, 0, vis, depth);
    ok(vis.GetCount() == 0 && depth.GetCount() == 0, "an empty tree has no rows\n");
}

static void TestAdoptCaches()
{
    SM2ITEM oldRoot, newRoot;
    SM2ITEM *oldItem = Item(&oldRoot, L"Notepad", FALSE);
    SM2ITEM *newItem = Item(&newRoot, L"Notepad", FALSE);
    SM2ITEM *changed = Item(&newRoot, L"Paint", FALSE);
    SM2ITEM *oldChanged = Item(&oldRoot, L"Paint", FALSE);
    CAtlArray<SM2ITEM*> flatOld, flatNew;

    oldItem->Written = newItem->Written = 42;
    oldItem->szTargetPath = L"C:\\Windows\\notepad.exe";
    oldItem->bTargetTried = TRUE;
    oldChanged->Written = 1;
    oldChanged->szTargetPath = L"C:\\old.exe";
    oldChanged->bTargetTried = TRUE;
    changed->Written = 2;

    SM2FlattenTree(&oldRoot, flatOld);
    SM2FlattenTree(&newRoot, flatNew);
    SM2AdoptCaches(flatNew, flatOld);
    ok(newItem->bTargetTried && !wcscmp(newItem->szTargetPath, L"C:\\Windows\\notepad.exe"),
       "an unchanged item keeps its resolved target\n");
    ok(!changed->bTargetTried && changed->szTargetPath.IsEmpty(), "a rewritten item is resolved again\n");
}

static void TestPaths()
{
    CStringW path;
    WCHAR windir[MAX_PATH];

    ok(!SM2NormalizePath(NULL, path) && !SM2NormalizePath(L"", path), "empty paths are refused\n");
    ok(SM2NormalizePath(L"%SystemRoot%\\System32\\..\\notepad.exe", path), "path normalized\n");
    GetWindowsDirectoryW(windir, _countof(windir));
    CStringW expected = CStringW(windir) + L"\\notepad.exe";
    ok(!path.CompareNoCase(expected), "normalized to %ls, expected %ls\n", (LPCWSTR)path, (LPCWSTR)expected);
}

START_TEST(StartModel)
{
    TestTree();
    TestVisibleTree();
    TestAdoptCaches();
    TestPaths();
}
