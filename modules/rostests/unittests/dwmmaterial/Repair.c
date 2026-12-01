/*
 * PROJECT:     LiberNT DWM - Unit-tests
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     Test the repair that blur captures add to a frame's damage
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#include <windows.h>
#include <libernt/dwmframe.h>

#include "gpurepair.h"

static const DWM_GPU_SCENE_SPACE Space = {0, 0, 1280, 800, 40, {24, 12, 24, 32}};

static void InitGlass(DWM_WIN *Window, LONG X, LONG Y, LONG Width, LONG Height, ULONG Surface)
{
    ZeroMemory(Window, sizeof(*Window));
    Window->x = X;
    Window->y = Y;
    Window->cx = Width;
    Window->cy = Height;
    Window->SurfaceId = Surface;
    Window->Generation = 1;
    Window->Alpha = 255;
    Window->BackdropType = DWM_BACKDROP_TRANSIENT;
    Window->BackdropRegion = DWM_BACKDROP_REGION_NONCLIENT;
    Window->BackdropOpacity = 200;
}

static void Request(DWM_GPU_REPAIR_SET *Set, LONG Left, LONG Top, LONG Right, LONG Bottom)
{
    RECT Rect = {Left, Top, Right, Bottom};
    Set->Count = 0;
    DwmGpuRepairAdd(Set, Rect);
}

static void Repair(DWM_GPU_REPAIR_SET *Set, const DWM_WIN *Windows, ULONG Count, const DWM_GPU_SCENE_SPACE *Scene,
                   const BOOL *Cached, const BOOL *Partial)
{
    DWM_GPU_REPAIR_SET Changes = *Set;
    DwmGpuRepairPartialCaptures(Set, &Changes, Windows, Count, Scene, Cached, Partial);
}

#define ok_set1(Set, l, t, r, b) \
    ok((Set).Count == 1 && (Set).Parts[0].left == (l) && (Set).Parts[0].top == (t) && \
       (Set).Parts[0].right == (r) && (Set).Parts[0].bottom == (b), \
       "Repair is %lu parts, first %ld,%ld,%ld,%ld\n", (Set).Count, (Set).Parts[0].left, \
       (Set).Parts[0].top, (Set).Parts[0].right, (Set).Parts[0].bottom)

static void TestSingleGlass(void)
{
    BOOL Cached[2] = {FALSE, FALSE}, Partial[2] = {TRUE, FALSE};
    DWM_GPU_REPAIR_SET Set, Changes;
    DWM_WIN Windows[1];

    InitGlass(&Windows[0], 100, 100, 400, 300, 1);

    Request(&Set, 300, 200, 310, 210);
    Repair(&Set, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 272, 172, 338, 238);

    Request(&Set, 85, 85, 95, 95);
    Repair(&Set, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 80, 80, 123, 123);

    Request(&Set, 300, 200, 310, 210);
    Changes.Count = 0;
    DwmGpuRepairPartialCaptures(&Set, &Changes, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 300, 200, 310, 210);

    Request(&Set, 600, 600, 610, 610);
    Repair(&Set, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 600, 600, 610, 610);

    Partial[0] = FALSE;
    Request(&Set, 300, 200, 310, 210);
    Repair(&Set, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 300, 200, 310, 210);

    Cached[0] = TRUE;
    Repair(&Set, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 300, 200, 310, 210);
}

static void TestStack(void)
{
    BOOL Cached[2] = {FALSE, FALSE}, Partial[2] = {FALSE, TRUE};
    DWM_GPU_REPAIR_SET Set;
    DWM_WIN Windows[2];

    InitGlass(&Windows[0], 100, 100, 400, 300, 1);
    InitGlass(&Windows[1], 290, 150, 100, 100, 2);

    Request(&Set, 150, 150, 160, 160);
    Repair(&Set, Windows, 2, &Space, Cached, Partial);
    ok_set1(Set, 150, 150, 160, 160);

    Request(&Set, 240, 200, 250, 210);
    Repair(&Set, Windows, 2, &Space, Cached, Partial);
    ok(Set.Count == 2, "Repair is %lu parts\n", Set.Count);
    ok((Set.Parts[0].left == 240 && Set.Parts[1].left == 270) || (Set.Parts[1].left == 240 && Set.Parts[0].left == 270),
       "Parts start at %ld and %ld\n", Set.Parts[0].left, Set.Parts[1].left);
    if (Set.Count == 2)
    {
        const RECT *Ring = Set.Parts[0].left == 270 ? &Set.Parts[0] : &Set.Parts[1];
        ok(Ring->top == 144 && Ring->right == 306 && Ring->bottom == 266,
           "Upper ring is %ld,%ld,%ld,%ld\n", Ring->left, Ring->top, Ring->right, Ring->bottom);
    }

    Cached[0] = TRUE;
    Request(&Set, 240, 200, 250, 210);
    Repair(&Set, Windows, 2, &Space, Cached, Partial);
    ok_set1(Set, 240, 200, 250, 210);
}

static void TestExplicitBlur(void)
{
    BOOL Cached[1] = {FALSE}, Partial[1] = {TRUE};
    DWM_GPU_REPAIR_SET Set;
    DWM_WIN Windows[1];

    InitGlass(&Windows[0], 0, 700, 1280, 100, 1);
    Windows[0].BackdropType = 0;
    Windows[0].BlurFlags = DWM_BLUR_ENABLE | DWM_BLUR_REGION_ENTIRE_WINDOW;
    Request(&Set, 600, 750, 610, 760);
    Repair(&Set, Windows, 1, &Space, Cached, Partial);
    ok_set1(Set, 552, 702, 658, 800);
}

static void TestRepairAdd(void)
{
    DWM_GPU_REPAIR_SET Set = {0};
    RECT Rects[DWM_GPU_REPAIR_PARTS + 1];
    ULONG Index;

    for (Index = 0; Index < DWM_GPU_REPAIR_PARTS; ++Index)
        SetRect(&Rects[Index], (LONG)Index * 100, 0, (LONG)Index * 100 + 10, 10);
    SetRect(&Rects[DWM_GPU_REPAIR_PARTS], 0, 20, 10, 30);
    for (Index = 0; Index < ARRAYSIZE(Rects); ++Index)
        DwmGpuRepairAdd(&Set, Rects[Index]);
    ok(Set.Count == DWM_GPU_REPAIR_PARTS,"Repair is %lu parts\n", Set.Count);
    for (Index = 0; Index < Set.Count; ++Index)
    {
        if (Set.Parts[Index].left == 0)
            ok(Set.Parts[Index].top == 0 && Set.Parts[Index].right == 10 && Set.Parts[Index].bottom == 30,
               "Merged part is %ld,%ld,%ld,%ld\n", Set.Parts[Index].left, Set.Parts[Index].top,
               Set.Parts[Index].right, Set.Parts[Index].bottom);
    }

    Set.Count = 0;
    DwmGpuRepairAdd(&Set, Rects[0]);
    DwmGpuRepairAdd(&Set, Rects[0]);
    ok_set1(Set, 0, 0, 10, 10);
    Rects[1].left = 10;
    DwmGpuRepairAdd(&Set, Rects[1]);
    ok_set1(Set, 0, 0, 110, 10);
    Rects[2].right = Rects[2].left;
    DwmGpuRepairAdd(&Set, Rects[2]);
    ok_set1(Set, 0, 0, 110, 10);
}

static void TestBaseDirty(void)
{
    DWM_WIN Window;
    RECT Dirty;

    ZeroMemory(&Window, sizeof(Window));
    Window.BaseUpdateId = 12;
    Window.BasePreviousUpdateId = 11;
    SetRect((RECT *)&Window.BaseDirtyRect, 15, 54, 16, 69);
    ok(DwmGpuBaseDirty(&Window, 11, 960, 522, &Dirty), "A caret update was not partial\n");
    ok(Dirty.left == 15 && Dirty.top == 54 && Dirty.right == 16 && Dirty.bottom == 69,
       "Dirty is %ld,%ld,%ld,%ld\n", Dirty.left, Dirty.top, Dirty.right, Dirty.bottom);
    ok(!DwmGpuBaseDirty(&Window, 10, 960, 522, &Dirty), "A skipped publication was partial\n");
    ok(!DwmGpuBaseDirty(&Window, 0, 960, 522, &Dirty), "A first publication was partial\n");
    Window.BasePreviousUpdateId = 0;
    ok(!DwmGpuBaseDirty(&Window, 0, 960, 522, &Dirty), "A publication without history was partial\n");
    Window.BasePreviousUpdateId = 11;
    SetRect((RECT *)&Window.BaseDirtyRect, 950, 0, 961, 10);
    ok(!DwmGpuBaseDirty(&Window, 11, 960, 522, &Dirty), "Dirty bounds outside the surface were used\n");
    SetRect((RECT *)&Window.BaseDirtyRect, 10, 10, 10, 20);
    ok(!DwmGpuBaseDirty(&Window, 11, 960, 522, &Dirty), "Empty dirty bounds were used\n");
}

START_TEST(Repair)
{
    TestBaseDirty();
    TestSingleGlass();
    TestStack();
    TestExplicitBlur();
    TestRepairAdd();
}
