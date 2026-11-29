/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The LINK_CONFIG_CMD builder, free of NDIS so the host test can pin every field it
 *              writes against the reference's command at the version the image declares
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/*
 * Sources (LICENSING.md rule 7: interfaces and data formats dictated by function, re-declared
 * from the Linux iwlwifi files named per block, GPL-2.0 OR BSD-3-Clause, definitions only):
 *   fw/api/mac-cfg.h:690-757   struct iwl_link_config_cmd, LINK_CONTEXT_CONFIG_CMD_API_S_VER_9
 *                              (the image declares 9), 208 bytes at the offsets of iwlhw.h
 *                              IWL_LINK_*; enum iwl_link_ctx_modify_flags (:516-527) and
 *                              enum iwl_link_ctx_flags (:564-573)
 *   fw/api/mac.h:23-28         enum iwl_ac: the firmware's access categories in order AC_BK,
 *                              AC_BE, AC_VI, AC_VO; :284-290 struct iwl_ac_qos; :260-262
 *                              enum iwl_mac_qos_flags
 *   mvm/link.c:73-243          iwl_mvm_link_changed: the fields it fills for a MODIFY and the
 *                              mask it sends (:231, the caller's); the active flag is written whatever
 *                              the mask (:132), the firmware taking it for the mask's active bit alone
 *                              (:91-116, :240-241); :153-154 bi = beacon_int, dtim_interval =
 *                              beacon_int * dtim_period; :209 flags; :222-229 send_cmd
 *   mvm/mac-ctxt.c:325-427     iwl_mvm_ack_rates and iwl_mvm_set_fw_basic_rates: the four CCK rates on
 *                              both bands (:398-405, the lowest ones added whatever the basic set), the
 *                              basic OFDM rates with the mandatory 6, 12 and 24 Mbps (:378-383; the
 *                              driver knows no basic set and sends the mandatory three alone)
 *   mvm/mac-ctxt.c:475-508     iwl_mvm_set_fw_qos_params: ac[ucode_ac] through
 *                              mac80211_ac_to_ucode_ac (mvm/utils.c:193-200: VO 3, VI 2, BE 1,
 *                              BK 0), edca_txop = txop * 32, MAC_QOS_FLG_UPDATE_EDCA with QoS;
 *                              MAC_QOS_FLG_TGN (fw/api/mac.h:261, HT enabled) it sets for an HT
 *                              channel, which a link on legacy rates alone is not
 *   mvm/link.c:189-209         the HE parameters, the MU EDCA flag and the BSS color flag are
 *                              set only for an HE link: a link without HE carries flags 0 and
 *                              zero trig_based_txf, htc and rand_alloc fields
 */

#define IWL_LINK_QOS_UPDATE_EDCA       IWL_BIT(0)   /* fw/api/mac.h:260 MAC_QOS_FLG_UPDATE_EDCA: the ac[]
                                                     * of a QoS station */
#define IWL_LINK_CCK_ACK_RATES         0x0F         /* 1, 2, 5.5 and 11 Mbps on both bands: the reference's
                                                      * ack rates carry them where they are never used too
                                                      * (mvm/mac-ctxt.c:385-405) */
#define IWL_LINK_OFDM_RATE_MASK        0x15         /* 6, 12 and 24 Mbps */
#define IWL_LINK_ADDRESS_LENGTH        6            /* an 802.11 address */
#define IWL_LINK_AC_NUM                4            /* the four access categories of ac[] the
                                                     * driver fills; the reference leaves the
                                                     * fifth (AC_NUM) at its default */

/* The EDCA defaults of a QoS station in the firmware's access-category order (fw/api/mac.h:23-28:
 * BK, BE, VI, VO; mac80211's defaults as iwl_mvm_set_fw_qos_params writes them, the txop in
 * microseconds as the firmware takes it, 32 per mac80211 unit): cw_min, cw_max, aifsn, fifo and
 * edca_txop of each */
typedef struct _IWL_LINK_EDCA
{
    unsigned short CwMin;
    unsigned short CwMax;
    unsigned char Aifsn;
    unsigned char Fifo;          /* fifos_mask, BIT(fifo); not in use since the command's _VER_3 */
    unsigned short TxopUs;
} IWL_LINK_EDCA, *PIWL_LINK_EDCA;

static inline
void
IwlLinkEdcaDefaults(
    IWL_LINK_EDCA *Ac)
{
    Ac[0].CwMin = 15;    Ac[0].CwMax = 1023;  Ac[0].Aifsn = 7;   Ac[0].Fifo = 0;   Ac[0].TxopUs = 0;     /* BK */
    Ac[1].CwMin = 15;    Ac[1].CwMax = 1023;  Ac[1].Aifsn = 3;   Ac[1].Fifo = 1;   Ac[1].TxopUs = 0;     /* BE */
    Ac[2].CwMin = 7;     Ac[2].CwMax = 15;    Ac[2].Aifsn = 2;   Ac[2].Fifo = 2;   Ac[2].TxopUs = 3008;  /* VI: 94 * 32 */
    Ac[3].CwMin = 3;     Ac[3].CwMax = 7;     Ac[3].Aifsn = 2;   Ac[3].Fifo = 3;   Ac[3].TxopUs = 1504;  /* VO: 47 * 32 */
}

/* What the driver knows of a link when it builds the command */
typedef struct _IWL_LINK_PARAMS
{
    unsigned long Action;            /* IWL_FW_CTXT_ACTION_* */
    unsigned long LinkId;
    unsigned long MacId;
    unsigned long PhyId;             /* the PHY context's id, IWL_FW_CTXT_INVALID while inactive */
    unsigned long ModifyMask;        /* IWL_LINK_MODIFY_*, a MODIFY alone */
    int Active;
    const unsigned char *Address;    /* the link's own address, six bytes; NULL leaves zeros */
    unsigned long Channel;           /* the channel the link goes to: the CCK rates and the slot
                                      * time follow its band */
    unsigned short BeaconInterval;   /* TU, the beacon interval of the BSS; 0 keeps 100 */
    unsigned char DtimPeriod;        /* beacon intervals per DTIM, the BSS's TIM element; 1 when
                                      * unknown */
} IWL_LINK_PARAMS, *PIWL_LINK_PARAMS;

static inline
void
IwlLinkPutLe16(
    unsigned char *Data,
    unsigned long Value)
{
    Data[0] = (unsigned char)Value;
    Data[1] = (unsigned char)(Value >> 8);
}

static inline
void
IwlLinkPutLe32(
    unsigned char *Data,
    unsigned long Value)
{
    Data[0] = (unsigned char)Value;
    Data[1] = (unsigned char)(Value >> 8);
    Data[2] = (unsigned char)(Value >> 16);
    Data[3] = (unsigned char)(Value >> 24);
}

/*
 * Build LINK_CONFIG_CMD (IWL_LINK_CMD_SIZE bytes) as the reference's iwl_mvm_link_changed sends
 * it (mvm/link.c:73-243) for a station link without HE: the identifiers and the address for every
 * action; for a MODIFY the active flag, the legacy rates (the four CCK rates on both bands, the short
 * slot time on 5 GHz alone), no protection, the EDCA defaults in the firmware's order with the QoS update
 * flag, the beacon interval and the DTIM interval (bi * dtim_period), flags 0 and the modify mask, the
 * caller's: the active flag alone at a join's activation, everything but the active flag after the
 * association.  The
 * fields the reference leaves at zero stay zero: listen_lmac (the command's _VER_1 field, the
 * union's block_tx and modify_bandwidth from _VER_5 and _VER_6), the HE parameters and their
 * flags, ref_bssid_addr and bssid_index (a nontransmitted BSS alone), ibss_bssid_addr, the
 * EHT puncture mask and the NPCA parameters.  Size is the caller's buffer and must be at least
 * IWL_LINK_CMD_SIZE.
 */
static inline
void
IwlLinkConfigBuild(
    unsigned char *Cmd,
    unsigned long Size,
    const IWL_LINK_PARAMS *P)
{
    IWL_LINK_EDCA Ac[IWL_LINK_AC_NUM];
    unsigned long i, BeaconInterval = P->BeaconInterval ? P->BeaconInterval : 100;
    unsigned char *Qos;
    int Five = P->Channel > 14;

    for (i = 0; i < Size; i++)
        Cmd[i] = 0;
    if (Size < IWL_LINK_CMD_SIZE)
        return;

    IwlLinkPutLe32(Cmd + IWL_LINK_ACTION, P->Action);
    IwlLinkPutLe32(Cmd + IWL_LINK_ID, P->LinkId);
    IwlLinkPutLe32(Cmd + IWL_LINK_MAC_ID, P->MacId);
    IwlLinkPutLe32(Cmd + IWL_LINK_PHY_ID, P->PhyId);
    if (P->Address)
        for (i = 0; i < IWL_LINK_ADDRESS_LENGTH; i++)
            Cmd[IWL_LINK_ADDRESS + i] = P->Address[i];
    Cmd[IWL_LINK_SPEC_ID] = 0;

    if (P->Action != IWL_FW_CTXT_ACTION_MODIFY)
        return;

    IwlLinkPutLe32(Cmd + IWL_LINK_MODIFY_MASK, P->ModifyMask);
    IwlLinkPutLe32(Cmd + IWL_LINK_ACTIVE, P->Active ? 1 : 0);
    IwlLinkPutLe32(Cmd + IWL_LINK_CCK_RATES, IWL_LINK_CCK_ACK_RATES);
    IwlLinkPutLe32(Cmd + IWL_LINK_OFDM_RATES, IWL_LINK_OFDM_RATE_MASK);
    IwlLinkPutLe32(Cmd + IWL_LINK_SHORT_PREAMBLE, 0);
    IwlLinkPutLe32(Cmd + IWL_LINK_SHORT_SLOT, Five ? 1 : 0);
    IwlLinkPutLe32(Cmd + IWL_LINK_PROTECTION, 0);

    IwlLinkPutLe32(Cmd + IWL_LINK_QOS_FLAGS, IWL_LINK_QOS_UPDATE_EDCA);
    IwlLinkEdcaDefaults(Ac);
    for (i = 0; i < IWL_LINK_AC_NUM; i++)
    {
        Qos = Cmd + IWL_LINK_AC + i * IWL_LINK_AC_SIZE;
        IwlLinkPutLe16(Qos + 0, Ac[i].CwMin);
        IwlLinkPutLe16(Qos + 2, Ac[i].CwMax);
        Qos[4] = Ac[i].Aifsn;
        Qos[5] = (unsigned char)IWL_BIT(Ac[i].Fifo);
        IwlLinkPutLe16(Qos + 6, Ac[i].TxopUs);
    }

    IwlLinkPutLe32(Cmd + IWL_LINK_BI, BeaconInterval);
    IwlLinkPutLe32(Cmd + IWL_LINK_DTIM, BeaconInterval * (P->DtimPeriod ? P->DtimPeriod : 1));
    IwlLinkPutLe32(Cmd + IWL_LINK_FLAGS, 0);
}
