/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The RX MPDU descriptor's layout by the notification version the image declares and
 *              the signal the reference derives from it, free of NDIS so the host test can pin
 *              both against fw/api/rx.h
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/*
 * Sources (LICENSING.md rule 7: interfaces and data formats dictated by function, re-declared
 * from the Linux iwlwifi files named per block, GPL-2.0 OR BSD-3-Clause, definitions only):
 *   fw/api/rx.h:645-700   struct iwl_rx_mpdu_desc: the common part from DW2 (mpdu_len 0,
 *                         mac_flags1 2, mac_flags2 3, amsdu_info 4, phy_info 5, mac_phy_band 7,
 *                         raw_csum 8, status 12, reorder_data 16; IWL_RX_DESC_SIZE_V1 is 20,
 *                         :702), then the union of v1 and v3
 *   fw/api/rx.h:461-541   struct iwl_rx_mpdu_desc_v1, RX_MPDU_RES_START_API_S_VER_4: rss_hash or
 *                         phy_data2 at 20, filter_match or phy_data3 at 24, rate_n_flags at 28,
 *                         energy_a 32, energy_b 33, channel 34, mac_context 35, gp2_on_air_rise
 *                         36, tsf_on_air_rise or phy_data0/1 at 40: 44 bytes
 *   fw/api/rx.h:544-643   struct iwl_rx_mpdu_desc_v3, VER_3 and VER_5 to VER_10: filter_match or
 *                         phy_data3 at 20, rss_hash or phy_data2 at 24, partial_hash 28,
 *                         raw_xsum 32, reserved_xsum 34, mac_context 35, rate_n_flags 36,
 *                         energy_a 40, energy_b 41, channel 42, ru 43, gp2_on_air_rise 44,
 *                         tsf_on_air_rise or phy_data0/1 at 48, phy_data5 56, reserved 60:
 *                         64 bytes (the offsets of iwlhw.h IWL_RX_MPDU_*)
 *   mvm/rxmq.c:2119-2150  iwl_mvm_rx_mpdu_mq takes the v3 layout for the AX210 family and later
 *                         and v1 before it (the BZ family of this device is later), the image
 *                         declares REPLY_RX_MPDU_CMD's notification version 10, a v3 one
 *   mvm/rxmq.c:301-324    iwl_mvm_get_signal_strength: each chain's energy negated, 0 is S8_MIN,
 *                         the signal the greater of the two (the beacon average that may override
 *                         it comes from statistics this driver does not request)
 */

typedef struct _IWL_RX_MPDU_LAYOUT
{
    unsigned long Size;             /* the descriptor's size: the frame follows it */
    unsigned long EnergyA;          /* the byte offsets of energy_a, energy_b and the channel */
    unsigned long EnergyB;
    unsigned long Channel;
} IWL_RX_MPDU_LAYOUT, *PIWL_RX_MPDU_LAYOUT;

/*
 * The descriptor layout of REPLY_RX_MPDU_CMD at the notification version the image declares:
 * version 4 is v1; versions 3 and 5 to 10 are v3, one layout; an undeclared version (99) is the
 * family's v3.
 */
static inline
void
IwlRxMpduLayout(
    unsigned char NotifVersion,
    IWL_RX_MPDU_LAYOUT *Layout)
{
    if (NotifVersion == 4)
    {
        Layout->Size = 44;
        Layout->EnergyA = 32;
        Layout->EnergyB = 33;
        Layout->Channel = 34;
    }
    else
    {
        Layout->Size = IWL_RX_MPDU_DESC_SIZE;
        Layout->EnergyA = IWL_RX_MPDU_ENERGY_A;
        Layout->EnergyB = IWL_RX_MPDU_ENERGY_B;
        Layout->Channel = IWL_RX_MPDU_CHANNEL;
    }
}

/* The signal of a frame in dBm from the two chains' energies, as the reference derives it
 * (mvm/rxmq.c:310-312): an energy of 0 is no chain (S8_MIN, -128), else its negation; the
 * signal is the greater of the two */
static inline
long
IwlRxMpduSignal(
    unsigned char EnergyA,
    unsigned char EnergyB)
{
    long A = EnergyA ? -(long)EnergyA : -128;
    long B = EnergyB ? -(long)EnergyB : -128;

    return A > B ? A : B;
}
