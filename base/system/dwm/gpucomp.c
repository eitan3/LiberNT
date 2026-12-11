/*
 * PROJECT:     LiberNT Desktop Window Manager
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Direct3D compositor backend dispatch
 * COPYRIGHT:   Copyright 2026 LiberNT Team
 */

#include <windows.h>
#include <libernt/dwmframe.h>

#include "gpucomp.h"
#include "gpud3d.h"
#include "presenttrace.h"

BOOL
DwmGpuComposePrepare(void)
{
    return DwmD3dIsActive() || DwmD3dPrepare();
}

BOOL
DwmGpuComposePreparing(void)
{
    return DwmD3dPreparing();
}

DWM_GPU_INITIALIZE_RESULT
DwmGpuComposeInitialize(LONG Width, LONG Height)
{
    return DwmD3dInitialize(Width, Height);
}

BOOL
DwmGpuComposeResize(LONG Width, LONG Height)
{
    return DwmD3dResize(Width, Height);
}

BOOL
DwmGpuComposeOutputMoved(void)
{
    return DwmD3dIsActive() && DwmD3dOutputMoved();
}

BOOL
DwmGpuComposeIsActive(void)
{
    return DwmD3dIsActive();
}

BOOL
DwmGpuComposeIsSoftware(void)
{
    return DwmD3dIsSoftware();
}

void
DwmGpuComposeScene(const DWM_WIN *Windows, ULONG Count,
                   const RECTL *BlurRects, ULONG BlurRectCount,
                   LONG OriginX, LONG OriginY, BOOL RefreshBackdrop,
                   ULONG BlurRadius, const RECT *ShadowMargins)
{
    if (DwmD3dIsActive())
    {
        DwmD3dScene(Windows, Count, BlurRects, BlurRectCount,
                    OriginX, OriginY, RefreshBackdrop, BlurRadius, ShadowMargins);
    }
}

void
DwmGpuComposePrepareWindow(const DWM_WIN *Window, ULONG Index)
{
    if (DwmD3dIsActive())
        DwmD3dPrepareWindow(Window, Index);
}

void
DwmGpuComposeBlurStats(ULONGLONG *Filtered, ULONGLONG *Reused)
{
    if (DwmD3dIsActive())
    {
        DwmD3dBlurStats(Filtered, Reused);
        return;
    }
    if (Filtered != NULL)
        *Filtered = 0;
    if (Reused != NULL)
        *Reused = 0;
}

BOOL
DwmGpuComposeRepairInfo(DWM_GPU_REPAIR_INFO *Info)
{
    return DwmD3dIsActive() && DwmD3dRepairInfo(Info);
}

BOOL
DwmGpuComposeNeedsSurfacePixels(const DWM_WIN *Window)
{
    return DwmD3dIsActive() && DwmD3dNeedsSurfacePixels(Window);
}

BOOL
DwmGpuComposeBegin(ULONG BackdropColor, const BYTE *BackdropPixels, BOOL RefreshBackdrop,
                   const RECT *Damage, ULONG DamageCount, ULONG ChangedCount)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_BEGIN);
    Result = DwmD3dBegin(BackdropColor, BackdropPixels, RefreshBackdrop, Damage, DamageCount, ChangedCount);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeWindow(const DWM_WIN *Window, const BYTE *Pixels,
                    LONG OriginX, LONG OriginY)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_WINDOW);
    Result = DwmD3dWindow(Window, Pixels, OriginX, OriginY);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeVisualTree(const DWM_WIN *Window, BOOL Topmost,
                        LONG OriginX, LONG OriginY)
{
    if (!DwmD3dIsActive())
        return FALSE;
    return DwmD3dVisualTree(Window, Topmost, OriginX, OriginY);
}

BOOL
DwmGpuComposeBlurRect(const RECT *Rect, ULONG Radius)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_BLUR);
    Result = DwmD3dBlurRect(Rect, Radius);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeCaptureBackdrop(const DWM_WIN *Window, const RECTL *Rectangles,
                             LONG OriginX, LONG OriginY, ULONG Radius)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_BLUR);
    Result = DwmD3dCaptureBackdrop(Window, Rectangles, OriginX, OriginY, Radius);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeBlurWindow(const DWM_WIN *Window, const RECTL *Rectangles,
                        LONG OriginX, LONG OriginY, ULONG Radius)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_BLUR);
    Result = DwmD3dBlurWindow(Window, Rectangles, OriginX, OriginY, Radius);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeWindowExtendedButtons(const DWM_WIN *Window, LONG OriginX, LONG OriginY)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_WINDOW);
    Result = DwmD3dWindowExtendedButtons(Window, OriginX, OriginY);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeWindowChrome(const DWM_WIN *Window, LONG OriginX, LONG OriginY)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_WINDOW);
    Result = DwmD3dWindowChrome(Window, OriginX, OriginY);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

BOOL
DwmGpuComposeShadow(const RECT *Bounds, LONGLONG X, LONGLONG Y,
                    LONG Width, LONG Height, const DWM_GPU_SHADOW *Shadow,
                    LONG Radius, ULONG WindowAlpha)
{
    DPT_SCOPE Trace;
    BOOL Result;

    if (!DwmD3dIsActive())
        return FALSE;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_SHADOW);
    Result = DwmD3dShadow(Bounds, X, Y, Width, Height, Shadow, Radius, WindowAlpha);
    DptEnd(&g_DwmPresentTrace, Trace, Result, 0);
    return Result;
}

static BOOL
DwmGpuComposeFrameEdgePart(LONGLONG X, LONGLONG Y, LONG Width, LONG Height, LONG Radius, ULONG Color,
                           BOOL Bevel, ULONG WindowAlpha, LONGLONG Left, LONGLONG Top, LONGLONG Right,
                           LONGLONG Bottom)
{
    RECT Part;

    if (Right <= Left || Bottom <= Top || Left < LONG_MIN || Top < LONG_MIN || Right > LONG_MAX || Bottom > LONG_MAX)
        return TRUE;
    SetRect(&Part, (LONG)Left, (LONG)Top, (LONG)Right, (LONG)Bottom);
    return DwmD3dFrameEdge(&Part, X, Y, Width, Height, Radius, Color, Bevel, WindowAlpha);
}

BOOL
DwmGpuComposeFrameEdge(LONGLONG X, LONGLONG Y, LONG Width, LONG Height, LONG Radius,
                       ULONG Outline, ULONG Bevel, ULONG WindowAlpha)
{
    LONG Outset = DWM_LIBER_FRAME_OUTSET, BottomBand;

    if (!DwmD3dIsActive())
        return FALSE;
    if (Width <= 0 || Height <= 0 || Radius < 0 || Radius > min(Width, Height) / 2 || WindowAlpha > 255)
        return FALSE;
    BottomBand = max(Height - Radius - Outset, Radius + Outset);
    return DwmGpuComposeFrameEdgePart(X, Y, Width, Height, Radius, Outline, FALSE, WindowAlpha,
                                      X - Outset, Y - Outset, X + Width + Outset, Y + Radius + Outset) &&
           DwmGpuComposeFrameEdgePart(X, Y, Width, Height, Radius, Outline, FALSE, WindowAlpha,
                                      X - Outset, Y + BottomBand, X + Width + Outset, Y + Height + Outset) &&
           DwmGpuComposeFrameEdgePart(X, Y, Width, Height, Radius, Outline, FALSE, WindowAlpha,
                                      X - Outset, Y + Radius + Outset, X, Y + BottomBand) &&
           DwmGpuComposeFrameEdgePart(X, Y, Width, Height, Radius, Outline, FALSE, WindowAlpha,
                                      X + Width, Y + Radius + Outset, X + Width + Outset, Y + BottomBand) &&
           DwmGpuComposeFrameEdgePart(X, Y, Width, Height, Radius, Bevel, TRUE, WindowAlpha,
                                      X, Y, X + Width, Y + Radius + Outset);
}

BOOL
DwmGpuComposeClientCopiesRetired(void)
{
    return DwmD3dIsActive() && DwmD3dClientCopiesRetired();
}

BOOL
DwmGpuComposeSupportsPointer(void)
{
    return DwmD3dIsActive();
}

BOOL
DwmGpuComposeHasPointerImage(void)
{
    return DwmD3dHasPointerImage();
}

BOOL
DwmGpuComposeSetPointerImage(LONG Width, LONG Height, const ULONG *Image, const ULONG *Invert)
{
    return DwmD3dSetPointerImage(Width, Height, Image, Invert);
}

BOOL
DwmGpuComposeMirror(HDC Screen, ULONG ReadRequest)
{
    return DwmD3dMirrorCanvas(Screen, ReadRequest);
}

BOOL
DwmGpuComposePointer(const RECT *Rect)
{
    return DwmD3dDrawPointer(Rect);
}

DWM_GPU_RESULT
DwmGpuComposeEnd(void)
{
    DPT_SCOPE Trace;
    DWM_GPU_RESULT Result;

    if (!DwmD3dIsActive())
        return DWM_GPU_FAILED;
    Trace = DptBegin(&g_DwmPresentTrace, DPT_SWAP);
    Result = DwmD3dEnd();
    DptEnd(&g_DwmPresentTrace, Trace, Result == DWM_GPU_COMPLETE || Result == DWM_GPU_DEFERRED, 0);
    return Result;
}

DWM_GPU_RESULT
DwmGpuComposeAbort(void)
{
    return DWM_GPU_FAILED;
}

DWM_GPU_RESULT
DwmGpuComposeRetry(void)
{
    return DwmD3dIsActive() ? DwmD3dRetry() : DWM_GPU_FAILED;
}

DWM_GPU_RESULT
DwmGpuComposeCheckOutput(void)
{
    return DwmD3dIsActive() ? DwmD3dCheckOutput() : DWM_GPU_FAILED;
}

void
DwmGpuComposeShutdown(void)
{
    DwmD3dShutdown();
}
