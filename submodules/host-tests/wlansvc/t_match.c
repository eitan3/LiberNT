/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The WLAN service's "is this BSS the profile's network" rule: a visible
 *              BSS by its SSID, a hidden one only for a nonBroadcast profile and a
 *              scan that named it.  Each row below kills one mutant of match.h.
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#include <stdio.h>
#include <string.h>

#include "match.h"

static int Failures;

#define Ssid(name) sizeof(name) - 1, (const unsigned char *)(name)

static void
Expect(int Value, int Wanted, const char *What)
{
    if (Value != Wanted)
    {
        printf("t_match.c: %s: got %d, wanted %d\n", What, Value, Wanted);
        Failures++;
    }
}

int main(void)
{
    /* a visible network: its SSID alone, whatever the last scan probed for */
    Expect(WlanSvcBssIsProfileNetwork(Ssid("ReactOS-Open"), 0, Ssid("ReactOS-Open"), 0, NULL), 1,
           "visible BSS, broadcast scan");
    Expect(WlanSvcBssIsProfileNetwork(Ssid("ReactOS-Open"), 0, Ssid("ReactOS-Open"), Ssid("HiddenNet")), 1,
           "visible BSS, scan directed at another name");
    Expect(WlanSvcBssIsProfileNetwork(Ssid("abc"), 0, Ssid("abd"), 0, NULL), 0,
           "visible BSS of another name of the same length");
    Expect(WlanSvcBssIsProfileNetwork(Ssid("abc"), 0, Ssid("ab"), 0, NULL), 0,
           "visible BSS that is a prefix of the name");

    /* the hidden network: the profile says nonBroadcast and the scan named it */
    Expect(WlanSvcBssIsProfileNetwork(Ssid("HiddenNet"), 1, 0, (const unsigned char *)"", Ssid("HiddenNet")), 1,
           "hidden BSS, scan directed at the profile's name");
    /* a broadcast scan alone never matches a hidden BSS (Windows' rule) */
    Expect(WlanSvcBssIsProfileNetwork(Ssid("HiddenNet"), 1, 0, (const unsigned char *)"", 0, NULL), 0,
           "hidden BSS after a broadcast scan");
    /* a scan directed at another network does not make it this profile's */
    Expect(WlanSvcBssIsProfileNetwork(Ssid("HiddenNet"), 1, 0, (const unsigned char *)"", Ssid("HiddenNeX")), 0,
           "hidden BSS, scan directed at another name of the same length");
    Expect(WlanSvcBssIsProfileNetwork(Ssid("HiddenNet"), 1, 0, (const unsigned char *)"", Ssid("HiddenNet2")), 0,
           "hidden BSS, scan directed at a longer name it is a prefix of");
    Expect(WlanSvcBssIsProfileNetwork(Ssid("HiddenNet"), 1, 0, (const unsigned char *)"", Ssid("HiddenNe")), 0,
           "hidden BSS, scan directed at a shorter name");
    /* a profile that does not say nonBroadcast never owns a hidden BSS */
    Expect(WlanSvcBssIsProfileNetwork(Ssid("HiddenNet"), 0, 0, (const unsigned char *)"", Ssid("HiddenNet")), 0,
           "hidden BSS, profile without nonBroadcast");

    printf("t_match.c: %d rows, %d failures\n", 10, Failures);
    return Failures != 0;
}
