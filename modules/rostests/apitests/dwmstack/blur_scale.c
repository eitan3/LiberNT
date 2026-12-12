/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the resolution the compositor filters a glass blur at
 * COPYRIGHT:   Copyright 2026 Eitan Hadar
 */

#include <apitest.h>
#include <windows.h>
#include <math.h>
#include "../../../../base/system/dwm/material.h"

/* The texels the five layers of a progressive blur read for each pixel of the band: two passes of 3 Sigma either side,
 * two texels a read */
static double
ProgressiveReads(ULONG Strength)
{
    double Reads = 0.0;
    ULONG Layer;

    for (Layer = 0; Layer < 5; ++Layer)
    {
        double Sigma = Strength / (double)(1u << (4 - Layer));
        ULONG Halvings = DwmGaussianHalvings(Sigma, 2);
        ULONG Radius = (ULONG)ceil(3.0 * Sigma / (1u << Halvings));

        Reads += 2.0 * (1 + 2 * ((Radius + 1) / 2)) / (1u << (2 * Halvings));
    }
    return Reads;
}

START_TEST(blur_scale)
{
    ULONG Radius;

    for (Radius = 1; Radius <= 64; ++Radius)
    {
        ULONG Scale = DwmGaussianScale(Radius);
        ULONG Filtered = (Radius + Scale - 1) / Scale;
        double Reads = 2.0 * (1 + 2 * ((Filtered + 1) / 2)) / (Scale * Scale);

        ok(Scale == 1 || Filtered >= 6, "radius %lu is filtered at 1/%lu with only %lu texels: the grid shows\n",
           Radius, Scale, Filtered);
        if (Radius >= 24)
            ok(Reads <= 3.0, "radius %lu reads %.1f texels for each pixel it covers\n", Radius, Reads);
    }
    ok(ProgressiveReads(48) <= 40.0, "the band behind the dock reads %.1f texels for each of its pixels\n",
       ProgressiveReads(48));
}
