/*
 * PROJECT:     LiberNT DWM - Unit-tests
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     Test the damage rectangles that win32k sends to the compositor
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#include <windows.h>
#include <libernt/dwmdamage.h>

C_ASSERT(FIELD_OFFSET(DWM_FRAME_HEADER, DamageRects) == 116 && sizeof(DWM_FRAME_HEADER) == 244);

static void Add(DWM_DAMAGE_LIST *List, LONG Left, LONG Top, LONG Right, LONG Bottom)
{
    RECTL Rect = {Left, Top, Right, Bottom};
    DwmDamageListAdd(List, &Rect);
}

static BOOL Listed(const DWM_DAMAGE_LIST *List, LONG Left, LONG Top, LONG Right, LONG Bottom)
{
    ULONG Index;

    for (Index = 0; Index < List->Count; ++Index)
    {
        const RECTL *Rect = &List->Rects[Index];
        if (Rect->left == Left && Rect->top == Top && Rect->right == Right && Rect->bottom == Bottom)
            return TRUE;
    }
    return FALSE;
}

static BOOL Covered(const DWM_DAMAGE_LIST *List, const RECTL *Rect)
{
    ULONG Index;

    for (Index = 0; Index < List->Count; ++Index)
    {
        const RECTL *Part = &List->Rects[Index];
        if (Part->left <= Rect->left && Part->top <= Rect->top && Part->right >= Rect->right &&
            Part->bottom >= Rect->bottom)
            return TRUE;
    }
    return FALSE;
}

static void TestEmpty(void)
{
    DWM_DAMAGE_LIST List = {0};
    RECTL Bounds;

    Add(&List, 10, 10, 10, 20);
    Add(&List, 10, 20, 30, 20);
    Add(&List, 30, 30, 20, 40);
    ok(List.Count == 0, "Empty rectangles made %lu parts\n", List.Count);
    Bounds = DwmDamageListBounds(&List);
    ok(Bounds.left == 0 && Bounds.top == 0 && Bounds.right == 0 && Bounds.bottom == 0,
       "Empty bounds are %ld,%ld,%ld,%ld\n", Bounds.left, Bounds.top, Bounds.right, Bounds.bottom);
    ok(DwmDamageListSendCount(&List) == 0, "An empty list sent rectangles\n");
}

static void TestSeparate(void)
{
    DWM_DAMAGE_LIST List = {0};
    RECTL Bounds;

    Add(&List, 120, 96, 121, 113);
    Add(&List, 460, 704, 820, 768);
    ok(List.Count == 2, "A caret and the dock made %lu parts\n", List.Count);
    ok(Listed(&List, 120, 96, 121, 113) && Listed(&List, 460, 704, 820, 768), "The parts changed\n");
    Bounds = DwmDamageListBounds(&List);
    ok(Bounds.left == 120 && Bounds.top == 96 && Bounds.right == 820 && Bounds.bottom == 768,
       "Bounds are %ld,%ld,%ld,%ld\n", Bounds.left, Bounds.top, Bounds.right, Bounds.bottom);
    ok(DwmDamageListSendCount(&List) == 2, "Two distant parts were not sent\n");

    List.Count = 0;
    Add(&List, 0, 0, 10, 10);
    ok(DwmDamageListSendCount(&List) == 0, "A single part was sent instead of the bounds\n");
}

static void TestOverlap(void)
{
    DWM_DAMAGE_LIST List = {0};

    Add(&List, 0, 0, 100, 100);
    Add(&List, 10, 10, 20, 20);
    ok(List.Count == 1 && Listed(&List, 0, 0, 100, 100), "A contained rectangle made %lu parts\n", List.Count);

    List.Count = 0;
    Add(&List, 10, 10, 20, 20);
    Add(&List, 30, 30, 40, 40);
    Add(&List, 0, 0, 100, 100);
    ok(List.Count == 1 && Listed(&List, 0, 0, 100, 100), "A containing rectangle left %lu parts\n", List.Count);

    List.Count = 0;
    Add(&List, 0, 0, 10, 10);
    Add(&List, 10, 0, 20, 10);
    ok(List.Count == 1 && Listed(&List, 0, 0, 20, 10), "Adjacent rectangles of one row made %lu parts\n",
       List.Count);
    Add(&List, 5, 0, 25, 10);
    ok(List.Count == 1 && Listed(&List, 0, 0, 25, 10), "An overlapping rectangle of one row made %lu parts\n",
       List.Count);

    List.Count = 0;
    Add(&List, 0, 0, 10, 10);
    Add(&List, 5, 5, 15, 15);
    ok(List.Count == 2, "Rectangles whose bounds add pixels made %lu parts\n", List.Count);
    ok(DwmDamageListSendCount(&List) == 2, "Overlapping rectangles that leave bounds pixels were not sent\n");

    List.Count = 0;
    Add(&List, 0, 0, 10, 10);
    Add(&List, 1, 1, 11, 11);
    ok(List.Count == 2, "Nearly equal rectangles made %lu parts\n", List.Count);
    ok(DwmDamageListSendCount(&List) == 0, "Rectangles covering more pixels than their bounds were sent\n");
}

static void TestOverflow(void)
{
    DWM_DAMAGE_LIST List = {0};
    ULONG Index;

    for (Index = 0; Index < DWM_MAX_DAMAGE_RECTS; ++Index)
        Add(&List, (LONG)Index * 100, 0, (LONG)Index * 100 + 10, 10);
    ok(List.Count == DWM_MAX_DAMAGE_RECTS, "Distant rectangles made %lu parts\n", List.Count);
    Add(&List, 300, 12, 310, 20);
    ok(List.Count == DWM_MAX_DAMAGE_RECTS, "An overflow made %lu parts\n", List.Count);
    ok(Listed(&List, 300, 0, 310, 20), "The overflow did not merge the nearest pair\n");
    for (Index = 0; Index < DWM_MAX_DAMAGE_RECTS; ++Index)
    {
        if (Index != 3)
            ok(Listed(&List, (LONG)Index * 100, 0, (LONG)Index * 100 + 10, 10), "Part %lu changed\n", Index);
    }

    List.Count = 0;
    for (Index = 0; Index < DWM_MAX_DAMAGE_RECTS - 1; ++Index)
        Add(&List, (LONG)Index * 100, 0, (LONG)Index * 100 + 10, 10);
    Add(&List, 612, 0, 620, 10);
    Add(&List, 5000, 5000, 5010, 5010);
    ok(List.Count == DWM_MAX_DAMAGE_RECTS, "An overflow made %lu parts\n", List.Count);
    ok(Listed(&List, 600, 0, 620, 10), "The overflow did not merge the nearest listed pair\n");
    ok(Listed(&List, 5000, 5000, 5010, 5010), "The new rectangle was merged instead of a closer pair\n");
}

static void TestMany(void)
{
    DWM_DAMAGE_LIST List = {0};
    RECTL Added[200], Union = {0, 0, 0, 0}, Bounds;
    ULONG Seed = 12345, Index, Missing = 0;

    for (Index = 0; Index < ARRAYSIZE(Added); ++Index)
    {
        LONG X, Y;

        Seed = Seed * 1103515245 + 12345;
        X = (LONG)((Seed >> 8) % 1400) - 60;
        Seed = Seed * 1103515245 + 12345;
        Y = (LONG)((Seed >> 8) % 900) - 50;
        SetRect((RECT *)&Added[Index], X, Y, X + 1 + (LONG)(Seed % 90), Y + 1 + (LONG)((Seed >> 16) % 40));
        DwmDamageListAdd(&List, &Added[Index]);
        Union = Index == 0 ? Added[0] : DwmDamageBounds(&Union, &Added[Index]);
        ok(List.Count >= 1 && List.Count <= DWM_MAX_DAMAGE_RECTS, "Adding %lu made %lu parts\n", Index, List.Count);
    }
    for (Index = 0; Index < ARRAYSIZE(Added); ++Index)
        Missing += !Covered(&List, &Added[Index]);
    ok(Missing == 0, "%lu added rectangles are not covered\n", Missing);
    Bounds = DwmDamageListBounds(&List);
    ok(Bounds.left == Union.left && Bounds.top == Union.top && Bounds.right == Union.right &&
       Bounds.bottom == Union.bottom, "Bounds are %ld,%ld,%ld,%ld, not %ld,%ld,%ld,%ld\n", Bounds.left,
       Bounds.top, Bounds.right, Bounds.bottom, Union.left, Union.top, Union.right, Union.bottom);
    for (Index = 0; Index < List.Count; ++Index)
    {
        ULONG Other;

        for (Other = 0; Other < List.Count; ++Other)
        {
            if (Other != Index)
                ok(DwmDamageMergeCost(&List.Rects[Index], &List.Rects[Other]) != 0,
                   "Parts %lu and %lu merge without cost\n", Index, Other);
        }
    }
}

static void TestOffscreen(void)
{
    DWM_DAMAGE_LIST List = {0};
    RECTL Wide = {LONG_MIN, LONG_MIN, LONG_MAX, LONG_MAX}, Left = {-400, 100, -100, 300};

    DwmDamageListAdd(&List, &Left);
    Add(&List, 1180, 100, 1480, 300);
    ok(List.Count == 2 && Listed(&List, -400, 100, -100, 300) && Listed(&List, 1180, 100, 1480, 300),
       "Rectangles past the screen edges were changed\n");
    ok(DwmDamageArea(&Left) == 60000, "The area left of the screen is %I64u\n", DwmDamageArea(&Left));
    ok(DwmDamageArea(&Wide) == 0xFFFFFFFFull * 0xFFFFFFFFull, "The widest area is %I64u\n", DwmDamageArea(&Wide));
    DwmDamageListAdd(&List, &Wide);
    ok(List.Count == 1 && Listed(&List, LONG_MIN, LONG_MIN, LONG_MAX, LONG_MAX),
       "The widest rectangle left %lu parts\n", List.Count);
    ok(DwmDamageListSendCount(&List) == 0, "The widest rectangle was sent as a list\n");
}

START_TEST(Damage)
{
    TestEmpty();
    TestSeparate();
    TestOverlap();
    TestOverflow();
    TestMany();
    TestOffscreen();
}
