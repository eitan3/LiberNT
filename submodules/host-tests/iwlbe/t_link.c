/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The LINK_CONFIG_CMD builder (iwllink.h) field by field against the reference's
 *              struct iwl_link_config_cmd at _VER_9 (fw/api/mac-cfg.h:690-757, the version the image
 *              declares) and the values iwl_mvm_link_changed sends for a station link without HE
 *              (mvm/link.c:73-243, mvm/mac-ctxt.c:475-508): the ADD of the start, the MODIFY of a
 *              join before the authentication, the beacon timing after it, the deactivation
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwllink.h"

static const unsigned char Address[6] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15 };

static unsigned long Le32(const unsigned char *Data)
{
    return (unsigned long)Data[0] | ((unsigned long)Data[1] << 8) | ((unsigned long)Data[2] << 16) |
           ((unsigned long)Data[3] << 24);
}

static unsigned long Le16(const unsigned char *Data)
{
    return (unsigned long)Data[0] | ((unsigned long)Data[1] << 8);
}

/* every byte of the command from From to To - 1 is zero */
static void AssertZero(const unsigned char *Cmd, unsigned long From, unsigned long To)
{
    unsigned long i;

    for (i = From; i < To; i++)
        assert(Cmd[i] == 0);
}

static void TestAdd(void)
{
    unsigned char Cmd[IWL_LINK_CMD_SIZE];
    IWL_LINK_PARAMS P;

    /* the start's ADD (mac.c IwlVifInit): mvm/link.c:43-78 iwl_mvm_add_link sends link_id, mac_id,
     * spec_link_id 0, phy_id FW_CTXT_INVALID and the link's address; the listen_lmac of versions
     * before 2 is not sent at version 9 */
    memset(&P, 0, sizeof(P));
    P.Action = IWL_FW_CTXT_ACTION_ADD;
    P.LinkId = 0;
    P.MacId = 0;
    P.PhyId = IWL_FW_CTXT_INVALID;
    P.Address = Address;
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(sizeof(Cmd) == 208 && IWL_LINK_CMD_SIZE == 208);
    assert(Le32(Cmd + IWL_LINK_ACTION) == IWL_FW_CTXT_ACTION_ADD);
    assert(Le32(Cmd + IWL_LINK_ID) == 0 && Le32(Cmd + IWL_LINK_MAC_ID) == 0);
    assert(Le32(Cmd + IWL_LINK_PHY_ID) == 0xFFFFFFFF);
    assert(memcmp(Cmd + IWL_LINK_ADDRESS, Address, 6) == 0 && Cmd[IWL_LINK_ADDRESS + 6] == 0);
    AssertZero(Cmd, IWL_LINK_MODIFY_MASK, IWL_LINK_CMD_SIZE);
    printf("add: action 1, link 0, mac 0, phy 0xffffffff, the address at 16, nothing else\n");
}

static void TestJoinModify(void)
{
    unsigned char Cmd[IWL_LINK_CMD_SIZE];
    IWL_LINK_PARAMS P;
    unsigned long Mask = IWL_LINK_MODIFY_ACTIVE;

    /* a 2.4 GHz join before the authentication (mac.c IwlVifJoin): the link made active with the active
     * flag alone in the mask, the one mask by which the reference changes a link's state (mvm/link.c:91-116,
     * :240-241); the rates, the protection, the QoS parameters and the beacon timing are in the command
     * as the reference fills them (mvm/link.c:137-154) for the mask alone decides what the firmware takes */
    memset(&P, 0, sizeof(P));
    P.Action = IWL_FW_CTXT_ACTION_MODIFY;
    P.LinkId = 0;
    P.MacId = 0;
    P.PhyId = 0;
    P.Address = Address;
    P.ModifyMask = Mask;
    P.Active = 1;
    P.Channel = 7;
    P.BeaconInterval = 100;
    P.DtimPeriod = 2;
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_ACTION) == IWL_FW_CTXT_ACTION_MODIFY);
    assert(Le32(Cmd + IWL_LINK_ID) == 0 && Le32(Cmd + IWL_LINK_MAC_ID) == 0 && Le32(Cmd + IWL_LINK_PHY_ID) == 0);
    assert(memcmp(Cmd + IWL_LINK_ADDRESS, Address, 6) == 0);
    assert(Le32(Cmd + IWL_LINK_MODIFY_MASK) == IWL_LINK_MODIFY_ACTIVE);
    assert(Le32(Cmd + IWL_LINK_ACTIVE) == 1);
    /* listen_lmac / block_tx, modify_bandwidth, reserved1: zero (fw/api/mac-cfg.h:698-704) */
    AssertZero(Cmd, 32, IWL_LINK_CCK_RATES);
    assert(Le32(Cmd + IWL_LINK_CCK_RATES) == 0x0F);
    assert(Le32(Cmd + IWL_LINK_OFDM_RATES) == 0x15);
    assert(Le32(Cmd + IWL_LINK_SHORT_PREAMBLE) == 0);
    assert(Le32(Cmd + IWL_LINK_SHORT_SLOT) == 0);
    assert(Le32(Cmd + IWL_LINK_PROTECTION) == 0);
    assert(Le32(Cmd + IWL_LINK_QOS_FLAGS) == 0x01);
    /* the access categories in the firmware's order (fw/api/mac.h:23-28: BK, BE, VI, VO), each
     * cw_min, cw_max, aifsn, fifos_mask, edca_txop (mac.h:284-290) */
    assert(Le16(Cmd + IWL_LINK_AC + 0 * 8 + 0) == 15 && Le16(Cmd + IWL_LINK_AC + 0 * 8 + 2) == 1023);
    assert(Cmd[IWL_LINK_AC + 0 * 8 + 4] == 7 && Cmd[IWL_LINK_AC + 0 * 8 + 5] == 0x01);
    assert(Le16(Cmd + IWL_LINK_AC + 0 * 8 + 6) == 0);
    assert(Le16(Cmd + IWL_LINK_AC + 1 * 8 + 0) == 15 && Le16(Cmd + IWL_LINK_AC + 1 * 8 + 2) == 1023);
    assert(Cmd[IWL_LINK_AC + 1 * 8 + 4] == 3 && Cmd[IWL_LINK_AC + 1 * 8 + 5] == 0x02);
    assert(Le16(Cmd + IWL_LINK_AC + 1 * 8 + 6) == 0);
    assert(Le16(Cmd + IWL_LINK_AC + 2 * 8 + 0) == 7 && Le16(Cmd + IWL_LINK_AC + 2 * 8 + 2) == 15);
    assert(Cmd[IWL_LINK_AC + 2 * 8 + 4] == 2 && Cmd[IWL_LINK_AC + 2 * 8 + 5] == 0x04);
    assert(Le16(Cmd + IWL_LINK_AC + 2 * 8 + 6) == 3008);
    assert(Le16(Cmd + IWL_LINK_AC + 3 * 8 + 0) == 3 && Le16(Cmd + IWL_LINK_AC + 3 * 8 + 2) == 7);
    assert(Cmd[IWL_LINK_AC + 3 * 8 + 4] == 2 && Cmd[IWL_LINK_AC + 3 * 8 + 5] == 0x08);
    assert(Le16(Cmd + IWL_LINK_AC + 3 * 8 + 6) == 1504);
    AssertZero(Cmd, IWL_LINK_AC + 4 * 8, IWL_LINK_BI);   /* the fifth ac, htc, rand_alloc, ndp, trig_based_txf */
    assert(Le32(Cmd + IWL_LINK_BI) == 100);
    assert(Le32(Cmd + IWL_LINK_DTIM) == 200);            /* beacon_int * dtim_period */
    AssertZero(Cmd, IWL_LINK_DTIM + 4, IWL_LINK_CMD_SIZE); /* puncture_mask, frame_time_rts_th,
                                                            * flags 0 (no HE: no BSS color, no MU EDCA),
                                                            * max_bssid_indicator, ref_bssid_addr,
                                                            * bssid_index, bss_color, spec_link_id 0,
                                                            * ibss, npca, prio_edca, reserved3 */
    assert(IWL_LINK_BI == 136 && IWL_LINK_DTIM == 140 && IWL_LINK_FLAGS == 148 && IWL_LINK_SPEC_ID == 166);

    /* the old builder wrote the access categories in the order BE, BK, VI, VO and the flag
     * BIT(1), LINK_FLG_MU_EDCA_CW at the pin (mac-cfg.h:566) beside zero MU EDCA parameters: the
     * new bytes differ from both */
    assert(Cmd[IWL_LINK_AC + 4] == 7 && Cmd[IWL_LINK_AC + 1 * 8 + 4] == 3);
    assert(Le32(Cmd + IWL_LINK_FLAGS) == 0);

    /* 5 GHz: the four CCK rates as on 2.4 GHz, the reference's ack rates carrying them on both bands
     * (mvm/mac-ctxt.c:398-405), and the short slot time */
    P.Channel = 48;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_CCK_RATES) == 0x0F && Le32(Cmd + IWL_LINK_SHORT_SLOT) == 1);
    assert(Le32(Cmd + IWL_LINK_OFDM_RATES) == 0x15 && Le32(Cmd + IWL_LINK_MODIFY_MASK) == IWL_LINK_MODIFY_ACTIVE);

    /* an unknown DTIM period is one, a zero beacon interval the default 100 (mvm/link.c:153) */
    P.DtimPeriod = 0;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_BI) == 100 && Le32(Cmd + IWL_LINK_DTIM) == 100);
    P.BeaconInterval = 0;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_BI) == 100 && Le32(Cmd + IWL_LINK_DTIM) == 100);
    P.BeaconInterval = 600;
    P.DtimPeriod = 3;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_BI) == 600 && Le32(Cmd + IWL_LINK_DTIM) == 1800);
    printf("join: MODIFY mask 0x01 active 1, cck 0x0f ofdm 0x15, qos 0x1, ac BK BE VI VO, bi 100 dtim 200, flags 0, "
           "the HE and multi-BSS fields zero; 5 GHz the same cck 0x0f, short slot 1\n");
}

static void TestAfterAssociation(void)
{
    unsigned char Cmd[IWL_LINK_CMD_SIZE];
    IWL_LINK_PARAMS P;

    /* after the association (mac.c IwlVifAssociated): everything but the active flag, as the reference
     * sends it at the ASSOC state (mvm/mac80211.c:3845-3848: the rates, the protection, the QoS parameters,
     * the beacon timing and the BSS color disable bit, the HE parameters dropped for a link without HE,
     * mvm/link.c:157-161, and the EHT parameters at PHY_CONTEXT_CMD version 6, :191-207); the active flag
     * is written though the mask does not cover it (link.c:132); mac-cfg.h:493-496, the beacon timing
     * "can be set only once after assoc" */
    memset(&P, 0, sizeof(P));
    P.Action = IWL_FW_CTXT_ACTION_MODIFY;
    P.PhyId = 0;
    P.Address = Address;
    P.ModifyMask = IWL_LINK_MODIFY_RATES | IWL_LINK_MODIFY_PROTECT | IWL_LINK_MODIFY_QOS |
                   IWL_LINK_MODIFY_BEACON | IWL_LINK_MODIFY_BSS_COLOR_DIS;
    P.Active = 1;
    P.Channel = 7;
    P.BeaconInterval = 100;
    P.DtimPeriod = 1;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_MODIFY_MASK) == 0x5e);
    assert(Le32(Cmd + IWL_LINK_ACTIVE) == 1 && Le32(Cmd + IWL_LINK_BI) == 100 && Le32(Cmd + IWL_LINK_DTIM) == 100);
    assert(Le32(Cmd + IWL_LINK_FLAGS) == 0 && Le32(Cmd + IWL_LINK_QOS_FLAGS) == 0x01);
    assert(Le32(Cmd + IWL_LINK_CCK_RATES) == 0x0F && Le32(Cmd + IWL_LINK_OFDM_RATES) == 0x15);

    /* the deactivation (mac.c IwlTearDownStation): the active flag alone, off, the PHY id kept as
     * the link had it (mvm/link.c:124-127) */
    P.ModifyMask = IWL_LINK_MODIFY_ACTIVE;
    P.Active = 0;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_MODIFY_MASK) == IWL_LINK_MODIFY_ACTIVE);
    assert(Le32(Cmd + IWL_LINK_ACTIVE) == 0 && Le32(Cmd + IWL_LINK_PHY_ID) == 0);
    printf("after: MODIFY mask 0x5e active 1 bi 100 dtim 100; deactivation mask 0x1 active 0\n");
}

static void TestBssFields(void)
{
    unsigned char Cmd[IWL_LINK_CMD_SIZE];
    IWL_LINK_PARAMS P;

    /* the BSS's rates and legacy parameters as IwlVifJoin hands them over (Adapter->LinkRates): the
     * bitmaps, the preamble mode and the slot time of a 2.4 GHz BSS, and the HT flag of an HT BSS */
    memset(&P, 0, sizeof(P));
    P.Action = IWL_FW_CTXT_ACTION_MODIFY;
    P.PhyId = 0;
    P.Address = Address;
    P.ModifyMask = IWL_LINK_MODIFY_RATES;
    P.Active = 1;
    P.Channel = 6;
    P.CckRates = 0x0B;
    P.OfdmRates = 0x55;
    P.ShortPreamble = 1;
    P.ShortSlot = 1;
    P.Ht = 1;
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_CCK_RATES) == 0x0B && Le32(Cmd + IWL_LINK_OFDM_RATES) == 0x55);
    assert(Le32(Cmd + IWL_LINK_SHORT_PREAMBLE) == 1 && Le32(Cmd + IWL_LINK_SHORT_SLOT) == 1);
    assert(Le32(Cmd + IWL_LINK_QOS_FLAGS) == (IWL_LINK_QOS_UPDATE_EDCA | IWL_LINK_QOS_TGN) && IWL_LINK_QOS_TGN == 0x02);
    /* the same BSS with the Barker preamble and the long slot: both clear, the HT flag kept */
    P.ShortPreamble = 0;
    P.ShortSlot = 0;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_SHORT_PREAMBLE) == 0 && Le32(Cmd + IWL_LINK_SHORT_SLOT) == 0);
    assert(Le32(Cmd + IWL_LINK_QOS_FLAGS) == 0x03 && Le32(Cmd + IWL_LINK_CCK_RATES) == 0x0B);
    /* a BSS without HT carries the update flag alone; the mandatory set when the driver knows no
     * basic rates; 5 GHz the short slot time whatever the BSS's */
    P.Ht = 0;
    P.CckRates = 0;
    P.OfdmRates = 0;
    P.Channel = 48;
    P.ShortPreamble = 1;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    assert(Le32(Cmd + IWL_LINK_QOS_FLAGS) == IWL_LINK_QOS_UPDATE_EDCA && Le32(Cmd + IWL_LINK_CCK_RATES) == 0x0F);
    assert(Le32(Cmd + IWL_LINK_OFDM_RATES) == 0x15 && Le32(Cmd + IWL_LINK_SHORT_SLOT) == 1);
    printf("bss fields: the bitmaps, the preamble, the slot time and the HT flag as given, the mandatory set and "
           "the 5 GHz slot time otherwise\n");
}

static void TestEdges(void)
{
    unsigned char Cmd[IWL_LINK_CMD_SIZE];
    IWL_LINK_PARAMS P;
    IWL_LINK_EDCA Ac[IWL_LINK_AC_NUM];

    /* a buffer too short for the command is zeroed over its length and nothing else is written */
    memset(&P, 0, sizeof(P));
    P.Action = IWL_FW_CTXT_ACTION_MODIFY;
    P.Active = 1;
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlLinkConfigBuild(Cmd, IWL_LINK_CMD_SIZE - 1, &P);
    AssertZero(Cmd, 0, IWL_LINK_CMD_SIZE - 1);
    assert(Cmd[IWL_LINK_CMD_SIZE - 1] == 0xA5);
    /* no address: zeros */
    P.Address = NULL;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &P);
    AssertZero(Cmd, IWL_LINK_ADDRESS, IWL_LINK_MODIFY_MASK);
    assert(Le32(Cmd + IWL_LINK_ACTION) == IWL_FW_CTXT_ACTION_MODIFY && Le32(Cmd + IWL_LINK_ACTIVE) == 1);
    /* the defaults table: the values of the four categories as the builder writes them */
    IwlLinkEdcaDefaults(Ac);
    assert(Ac[0].Aifsn == 7 && Ac[0].CwMin == 15 && Ac[0].TxopUs == 0);
    assert(Ac[1].Aifsn == 3 && Ac[2].Aifsn == 2 && Ac[2].TxopUs == 3008);
    assert(Ac[3].CwMin == 3 && Ac[3].CwMax == 7 && Ac[3].TxopUs == 1504 && Ac[3].Fifo == 3);
    printf("edges: a short buffer stays zero, no address is zeros, the defaults table\n");
}

int main(void)
{
    TestAdd();
    TestJoinModify();
    TestAfterAssociation();
    TestBssFields();
    TestEdges();
    printf("iwlbe link: the LINK_CONFIG builder pinned, 5 tests passed\n");
    return 0;
}
