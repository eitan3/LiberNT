/*
 * PROJECT:     LiberNT Desktop Window Manager
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     Bounded list of damage rectangles that win32k sends to the compositor
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#include <libernt/dwmframe.h>

typedef struct _DWM_DAMAGE_LIST
{
    ULONG Count;
    RECTL Rects[DWM_MAX_DAMAGE_RECTS];
} DWM_DAMAGE_LIST, *PDWM_DAMAGE_LIST;

static __inline BOOLEAN
DwmDamageEmpty(const RECTL *Rect)
{
    return Rect->left >= Rect->right || Rect->top >= Rect->bottom;
}

static __inline ULONGLONG
DwmDamageArea(const RECTL *Rect)
{
    return DwmDamageEmpty(Rect) ? 0 :
           (ULONGLONG)((LONGLONG)Rect->right - Rect->left) * (ULONGLONG)((LONGLONG)Rect->bottom - Rect->top);
}

static __inline RECTL
DwmDamageBounds(const RECTL *A, const RECTL *B)
{
    RECTL Bounds;

    Bounds.left = A->left < B->left ? A->left : B->left;
    Bounds.top = A->top < B->top ? A->top : B->top;
    Bounds.right = A->right > B->right ? A->right : B->right;
    Bounds.bottom = A->bottom > B->bottom ? A->bottom : B->bottom;
    return Bounds;
}

static __inline ULONGLONG
DwmDamageMergeCost(const RECTL *A, const RECTL *B)
{
    RECTL Bounds = DwmDamageBounds(A, B), Common;

    Common.left = A->left > B->left ? A->left : B->left;
    Common.top = A->top > B->top ? A->top : B->top;
    Common.right = A->right < B->right ? A->right : B->right;
    Common.bottom = A->bottom < B->bottom ? A->bottom : B->bottom;
    return DwmDamageArea(&Bounds) - DwmDamageArea(A) - DwmDamageArea(B) + DwmDamageArea(&Common);
}

static __inline VOID
DwmDamageListRemove(PDWM_DAMAGE_LIST List, ULONG Index)
{
    List->Rects[Index] = List->Rects[--List->Count];
}

static __inline VOID
DwmDamageListAbsorb(PDWM_DAMAGE_LIST List, RECTL *Rect)
{
    ULONG Index = 0;

    while (Index < List->Count)
    {
        if (DwmDamageMergeCost(&List->Rects[Index], Rect) == 0)
        {
            *Rect = DwmDamageBounds(&List->Rects[Index], Rect);
            DwmDamageListRemove(List, Index);
            Index = 0;
        }
        else
        {
            ++Index;
        }
    }
}

static __inline VOID
DwmDamageListAdd(PDWM_DAMAGE_LIST List, const RECTL *Rect)
{
    RECTL Pending = *Rect;

    if (DwmDamageEmpty(&Pending))
        return;
    for (;;)
    {
        ULONG First, Second, BestFirst = 0, BestSecond = 1;
        ULONGLONG BestCost = ~0ull;

        DwmDamageListAbsorb(List, &Pending);
        if (List->Count < DWM_MAX_DAMAGE_RECTS)
        {
            List->Rects[List->Count++] = Pending;
            return;
        }
        for (First = 0; First < List->Count; ++First)
        {
            for (Second = First + 1; Second <= List->Count; ++Second)
            {
                const RECTL *Other = Second == List->Count ? &Pending : &List->Rects[Second];
                ULONGLONG Cost = DwmDamageMergeCost(&List->Rects[First], Other);

                if (Cost < BestCost)
                {
                    BestCost = Cost;
                    BestFirst = First;
                    BestSecond = Second;
                }
            }
        }
        if (BestSecond == List->Count)
        {
            Pending = DwmDamageBounds(&List->Rects[BestFirst], &Pending);
            DwmDamageListRemove(List, BestFirst);
        }
        else
        {
            RECTL Merged = DwmDamageBounds(&List->Rects[BestFirst], &List->Rects[BestSecond]);

            DwmDamageListRemove(List, BestSecond);
            DwmDamageListRemove(List, BestFirst);
            DwmDamageListAbsorb(List, &Merged);
            List->Rects[List->Count++] = Merged;
        }
    }
}

static __inline RECTL
DwmDamageListBounds(const DWM_DAMAGE_LIST *List)
{
    RECTL Bounds = {0, 0, 0, 0};
    ULONG Index;

    for (Index = 0; Index < List->Count; ++Index)
        Bounds = Index == 0 ? List->Rects[0] : DwmDamageBounds(&Bounds, &List->Rects[Index]);
    return Bounds;
}

static __inline ULONG
DwmDamageListSendCount(const DWM_DAMAGE_LIST *List)
{
    RECTL Bounds = DwmDamageListBounds(List);
    ULONGLONG Area = 0;
    ULONG Index;

    for (Index = 0; Index < List->Count; ++Index)
        Area += DwmDamageArea(&List->Rects[Index]);
    return List->Count > 1 && Area < DwmDamageArea(&Bounds) ? List->Count : 0;
}
