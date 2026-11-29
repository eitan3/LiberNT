/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     OID_DOT11_EXTSTA_CAPABILITY's sizes in the order windot11.h lists them,
 *              free of NDIS so the host test can pin them against vwifi's answer
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

/* What this driver really keeps: one scan SSID, one desired BSSID, one desired SSID
 * (oid.c), no exclusion list (NOT_SUPPORTED), a privacy exemption list of four entries
 * (iwlsec.h IWL_PRIVACY_EXEMPTIONS, the transmit path's decisions), one pairwise key
 * (IwlSetKeyMappingKey), four group keys (Adapter->GroupKey), no WEP, no PMKID cache,
 * one per-station default key table.  vwifi answers the three list sizes as 1 too. */
#define IWL_EXTSTA_CAPABILITY_SIZES \
    1,          /* uScanSSIDListSize */ \
    1,          /* uDesiredBSSIDListSize */ \
    1,          /* uDesiredSSIDListSize */ \
    0,          /* uExcludedMacAddressListSize */ \
    4,          /* uPrivacyExemptionListSize */ \
    1,          /* uKeyMappingTableSize */ \
    4,          /* uDefaultKeyTableSize */ \
    0,          /* uWEPKeyValueMaxLength */ \
    0,          /* uPMKIDCacheSize */ \
    1           /* uMaxNumPerSTADefaultKeyTables */
