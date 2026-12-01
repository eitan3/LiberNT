/*
 * PROJECT:     LiberNT DWM - Unit-tests
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     Test which blur captures the compositor may serve from an earlier result
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <apitest.h>

#include <windows.h>
#include <libernt/dwmframe.h>

#include "gpugeometry.h"
#include "gpublurdamage.h"

static void InitWindow(DWM_WIN *Window, LONG X, LONG Y, LONG Width, LONG Height)
{
    ZeroMemory(Window, sizeof(*Window));
    Window->x = X;
    Window->y = Y;
    Window->cx = Width;
    Window->cy = Height;
    Window->SurfaceId = 1;
    Window->Generation = 1;
    Window->Alpha = 255;
}

static void TestServable(void)
{
    DWM_WIN Window;

    InitWindow(&Window, 100, 700, 400, 60);
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_NONE);

    Window.BlurFlags = DWM_BLUR_ENABLE | DWM_BLUR_REGION_ENTIRE_WINDOW;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_EXPLICIT);
    Window.BlurFlags = DWM_BLUR_ENABLE;
    Window.BlurRectCount = 1;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_EXPLICIT);
    Window.AnimFlags = DWM_ANIM_MAXIMIZE;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_NONE);
    Window.AnimFlags = 0;
    Window.LayerFlags = DWM_LWA_ALPHA;
    Window.Alpha = 0;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_NONE);
    Window.Alpha = 128;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_EXPLICIT);

    InitWindow(&Window, 100, 100, 400, 300);
    Window.BackdropType = DWM_BACKDROP_TRANSIENT;
    Window.BackdropRegion = DWM_BACKDROP_REGION_NONCLIENT;
    Window.BackdropOpacity = 200;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_MATERIAL);
    Window.BackdropOpacity = 255;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_NONE);
    Window.BackdropOpacity = 200;
    Window.BlurFlags = DWM_BLUR_ENABLE | DWM_BLUR_REGION_ENTIRE_WINDOW;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_NONE);
    Window.BlurFlags = 0;
    Window.BackdropRegion = DWM_BACKDROP_REGION_WINDOW;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_MATERIAL);
    Window.DxGlobalShare = 1;
    Window.DxUpdateId = 1;
    ok_int(DwmGpuServableCapture(&Window), DWM_GPU_CAPTURE_NONE);
}

static void TestExplicitCapture(void)
{
    RECTL Regions[2] = {{0, 0, 10, 10}, {390, 50, 400, 60}};
    DWM_WIN Window;
    RECT Capture;

    InitWindow(&Window, 100, 700, 400, 60);
    Window.BlurFlags = DWM_BLUR_ENABLE | DWM_BLUR_REGION_ENTIRE_WINDOW;
    ok(DwmGpuExplicitBlurCapture(&Window, NULL, 0, 0, 1280, 800, 16, &Capture), "Whole window capture is empty\n");
    ok(Capture.left == 84 && Capture.top == 684 && Capture.right == 516 && Capture.bottom == 776,
       "Capture is %ld,%ld,%ld,%ld\n", Capture.left, Capture.top, Capture.right, Capture.bottom);

    ok(DwmGpuExplicitBlurCapture(&Window, NULL, 0, 40, 1280, 800, 16, &Capture), "Offset capture is empty\n");
    ok(Capture.left == 84 && Capture.top == 644 && Capture.right == 516 && Capture.bottom == 736,
       "Offset capture is %ld,%ld,%ld,%ld\n", Capture.left, Capture.top, Capture.right, Capture.bottom);

    InitWindow(&Window, 0, 760, 1280, 40);
    Window.BlurFlags = DWM_BLUR_ENABLE | DWM_BLUR_REGION_ENTIRE_WINDOW;
    ok(DwmGpuExplicitBlurCapture(&Window, NULL, 0, 0, 1280, 800, 20, &Capture), "Edge capture is empty\n");
    ok(Capture.left == 0 && Capture.top == 740 && Capture.right == 1280 && Capture.bottom == 800,
       "Edge capture is %ld,%ld,%ld,%ld\n", Capture.left, Capture.top, Capture.right, Capture.bottom);

    InitWindow(&Window, 100, 700, 400, 60);
    Window.BlurFlags = DWM_BLUR_ENABLE;
    Window.BlurRectCount = ARRAYSIZE(Regions);
    ok(DwmGpuExplicitBlurCapture(&Window, Regions, 0, 0, 1280, 800, 4, &Capture), "Region capture is empty\n");
    ok(Capture.left == 96 && Capture.top == 696 && Capture.right == 504 && Capture.bottom == 764,
       "Region capture is %ld,%ld,%ld,%ld\n", Capture.left, Capture.top, Capture.right, Capture.bottom);

    Window.BlurRectCount = 0;
    ok(!DwmGpuExplicitBlurCapture(&Window, NULL, 0, 0, 1280, 800, 4, &Capture), "A blur without regions captured\n");

    InitWindow(&Window, 1400, 700, 100, 60);
    Window.BlurFlags = DWM_BLUR_ENABLE | DWM_BLUR_REGION_ENTIRE_WINDOW;
    ok(!DwmGpuExplicitBlurCapture(&Window, NULL, 0, 0, 1280, 800, 4, &Capture), "An offscreen blur captured\n");
}

START_TEST(BlurCapture)
{
    TestServable();
    TestExplicitCapture();
}
