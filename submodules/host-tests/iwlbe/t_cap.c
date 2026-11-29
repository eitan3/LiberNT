/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The BE200 miniport's OID_DOT11_EXTSTA_CAPABILITY sizes, in windot11.h's
 *              field order, pinned against vwifi's answer where the two share a field
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "iwlcap.h"

static const unsigned int Expected[] = {
    1,  /* uScanSSIDListSize: vwifi VWifiDot11QueryExtStaCapability answers 1 */
    1,  /* uDesiredBSSIDListSize: vwifi 1 (Adapter->DesiredBssid, one entry) */
    1,  /* uDesiredSSIDListSize: vwifi 1 (Adapter->DesiredSsid, one entry) */
    0,  /* uExcludedMacAddressListSize: no list, the OID is NOT_SUPPORTED */
    4,  /* uPrivacyExemptionListSize: four entries (iwlsec.h IWL_PRIVACY_EXEMPTIONS) */
    1,  /* uKeyMappingTableSize: one pairwise key (Adapter->MgmtTk) */
    4,  /* uDefaultKeyTableSize: Adapter->GroupKey[4] */
    0,  /* uWEPKeyValueMaxLength: no WEP */
    0,  /* uPMKIDCacheSize: no PMKID cache */
    1   /* uMaxNumPerSTADefaultKeyTables: one station */
};

int main(void)
{
    const unsigned int Sizes[] = { IWL_EXTSTA_CAPABILITY_SIZES };
    size_t i;

    assert(sizeof(Sizes) / sizeof(Sizes[0]) == 10);
    for (i = 0; i < 10; i++)
        assert(Sizes[i] == Expected[i]);

    /* the three list sizes nwifi's control.c queries the capability for (IOCTL_NWIFI_QUERY_CAPABILITY) */
    assert(Sizes[0] == 1 && Sizes[1] == 1 && Sizes[2] == 1);

    printf("iwlbe.cap: the ten capability sizes pinned\n");
    return 0;
}
