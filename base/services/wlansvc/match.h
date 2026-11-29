/*
 * PROJECT:     LiberNT WLAN Service
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * FILE:        base/services/wlansvc/match.h
 * PURPOSE:     Whether a scanned BSS is a profile's network, free of Windows
 *              headers so the host tests can run it (plain C types only)
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include <string.h>

/*
 * Does a BSS, with the SSID the scan reported for it, belong to a profile whose
 * SSID is Profile (of ProfileLen bytes) with the nonBroadcast flag NonBroadcast,
 * given the SSID the scan that produced the cache was directed at (ScanLen 0: a
 * broadcast scan)?
 *
 * A visible BSS matches by its SSID alone.  A hidden BSS reports an empty SSID
 * (its beacons carry an empty SSID IE and it answers only a probe request that
 * names it, IEEE 802.11 7.3.2.1), so it is the profile's network only when the
 * profile says the network does not broadcast and the scan named that network:
 * a hidden network is never matched from a broadcast scan alone.
 */
static inline int
WlanSvcBssIsProfileNetwork(unsigned long ProfileLen, const unsigned char *Profile,
                           int NonBroadcast,
                           unsigned long BssLen, const unsigned char *Bss,
                           unsigned long ScanLen, const unsigned char *Scan)
{
    if (BssLen == 0)
        return NonBroadcast && ScanLen == ProfileLen &&
               memcmp(Scan, Profile, ProfileLen) == 0;

    return BssLen == ProfileLen && memcmp(Bss, Profile, ProfileLen) == 0;
}
