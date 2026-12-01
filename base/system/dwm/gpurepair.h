/*
 * PROJECT:     LiberNT Desktop Window Manager
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     Repair sets and the repair a partially filtered capture adds
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#include "gpucomp.h"
#include "gpugeometry.h"
#include "gpublurdamage.h"
#include "gpuscenecache.h"

/* Disjoint rectangles repaired separately, so distant damage does not
 * redraw everything between it. */
typedef struct _DWM_GPU_REPAIR_SET
{
    RECT Parts[DWM_GPU_REPAIR_PARTS];
    ULONG Count;
} DWM_GPU_REPAIR_SET;

static inline LONGLONG
DwmGpuRepairArea(const RECT *Rect)
{
    return (LONGLONG)(Rect->right - Rect->left) * (Rect->bottom - Rect->top);
}

/* Adds a rectangle to a repair set, merging it with every part it touches.
 * A full set absorbs it into the part whose union grows least. */
static inline void
DwmGpuRepairAdd(DWM_GPU_REPAIR_SET *Set, RECT Rect)
{
    for (;;)
    {
        ULONG Index, Best = 0;
        LONGLONG BestGrowth = 0;

        if (Rect.left >= Rect.right || Rect.top >= Rect.bottom)
            return;
        assert(Set->Count <= DWM_GPU_REPAIR_PARTS);
        for (Index = 0; Index < Set->Count;)
        {
            const RECT *Part = &Set->Parts[Index];
            if (Part->left <= Rect.right && Rect.left <= Part->right &&
                Part->top <= Rect.bottom && Rect.top <= Part->bottom)
            {
                DwmGpuDamageUnion(&Rect, Part);
                Set->Parts[Index] = Set->Parts[--Set->Count];
                Index = 0;
            }
            else
            {
                ++Index;
            }
        }
        if (Set->Count < DWM_GPU_REPAIR_PARTS)
        {
            Set->Parts[Set->Count++] = Rect;
            return;
        }
        for (Index = 0; Index < Set->Count; ++Index)
        {
            RECT Union = Set->Parts[Index];
            LONGLONG Growth;
            DwmGpuDamageUnion(&Union, &Rect);
            Growth = DwmGpuRepairArea(&Union) - DwmGpuRepairArea(&Set->Parts[Index]) - DwmGpuRepairArea(&Rect);
            if (Index == 0 || Growth < BestGrowth)
            {
                Best = Index;
                BestGrowth = Growth;
            }
        }
        DwmGpuDamageUnion(&Rect, &Set->Parts[Best]);
        Set->Parts[Best] = Set->Parts[--Set->Count];
    }
}

/* Pixels of a filtered capture that a changed source pixel can reach: the
 * radius, the half-resolution filter and bilinear sampling of both passes. */
static inline LONG
DwmGpuCaptureHalo(ULONG Radius)
{
    return (LONG)Radius + 8;
}

/* A partial capture keeps its source and filters again only around the lower
 * pixels that changed. The window then differs there, so those pixels are
 * repaired, and they change in turn for the layers above: walk the scene
 * upward from the parts that change pixels. A cached capture changes nowhere. */
static inline void
DwmGpuRepairPartialCaptures(DWM_GPU_REPAIR_SET *Set, const DWM_GPU_REPAIR_SET *Changes,
                            const DWM_WIN *Windows, ULONG Count,
                            const DWM_GPU_SCENE_SPACE *Space, const BOOL *Cached, const BOOL *Partial)
{
    DWM_GPU_REPAIR_SET Changed = *Changes;
    ULONG Index, Part;

    for (Index = 0; Index < Count; ++Index)
    {
        const DWM_WIN *Window = &Windows[Index];
        BOOL Glass = Window->BackdropType == DWM_BACKDROP_TRANSIENT && Window->BackdropRegion != 0 &&
                     Window->BackdropOpacity < 255;
        DWM_GPU_REPAIR_SET Grown;
        RECT Capture;
        LONG Halo;

        assert(!Cached[Index] || !Partial[Index]);
        if (Cached[Index] || !DwmGpuSceneWindowBounds(Window, Space, TRUE, &Capture))
            continue;
        Halo = DwmGpuCaptureHalo(max(Glass ? DwmGpuMaterialBlurRadius(Window) : 0,
                                     (Window->BlurFlags & DWM_BLUR_ENABLE) ? Space->BlurRadius : 0));
        Grown.Count = 0;
        for (Part = 0; Part < Changed.Count; ++Part)
        {
            RECT Reached;
            if (!IntersectRect(&Reached, &Changed.Parts[Part], &Capture))
                continue;
            InflateRect(&Reached, Halo, Halo);
            if (IntersectRect(&Reached, &Reached, &Capture))
                DwmGpuRepairAdd(&Grown, Reached);
        }
        for (Part = 0; Part < Grown.Count; ++Part)
        {
            DwmGpuRepairAdd(&Changed, Grown.Parts[Part]);
            if (Partial[Index])
                DwmGpuRepairAdd(Set, Grown.Parts[Part]);
        }
    }
}
