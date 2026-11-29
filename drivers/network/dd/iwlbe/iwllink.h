/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The LINK_CONFIG_CMD builder and the BSS's rates it fills, free of NDIS so the host
 *              test can pin every field it writes against the reference's command at the version
 *              the image declares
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
 *                              (:91-116, :240-241); :137-141 the rates, the preamble and the slot
 *                              time; :153-154 bi = beacon_int, dtim_interval =
 *                              beacon_int * dtim_period; :209 flags; :222-229 send_cmd
 *   mvm/mac-ctxt.c:325-427     iwl_mvm_ack_rates and iwl_mvm_set_fw_basic_rates: the basic rates of
 *                              the BSS (a rate whose octet in the Supported Rates or the Extended
 *                              Supported Rates element has its MSB set) as two bitmaps, a CCK rate
 *                              at its index and an OFDM rate at its index less IWL_FIRST_OFDM_RATE,
 *                              the indexes of the band's bitrates (iwl-nvm-parse.c:115-129: 1, 2,
 *                              5.5 and 11 Mbps 0 to 3, 6 to 54 Mbps 4 to 11), every mandatory rate
 *                              lower than the lowest basic one added, 6 and 1 Mbps always
 *                              (:385-405), the four CCK rates on both bands;
 *                              cck_short_preamble and short_slot are link_conf's use_short_preamble
 *                              and use_short_slot (:140-141), which mac80211 takes from the BSS's
 *                              ERP element and capability field (net/mac80211 is not in the
 *                              reference set)
 *   mvm/mac-ctxt.c:475-508     iwl_mvm_set_fw_qos_params: ac[ucode_ac] through
 *                              mac80211_ac_to_ucode_ac (mvm/utils.c:193-200: VO 3, VI 2, BE 1,
 *                              BK 0), edca_txop = txop * 32, MAC_QOS_FLG_UPDATE_EDCA with QoS;
 *                              MAC_QOS_FLG_TGN (fw/api/mac.h:261, HT is enabled) it sets for a
 *                              channel that is not 20_NOHT (:504-505): an HT BSS
 *   mvm/link.c:189-209         the HE parameters, the MU EDCA flag and the BSS color flag are
 *                              set only for an HE link: a link without HE carries flags 0 and
 *                              zero trig_based_txf, htc and rand_alloc fields
 *   IEEE 802.11-2020 9.4.1.4, 9.4.2.3, 9.4.2.13, 9.4.2.14 (from memory, the standard is not in
 *                              the reference set): the Capability field's Short Preamble bit 5 and
 *                              Short Slot Time bit 10; the basic-rate mark of a rate octet; the
 *                              ERP element's Barker_Preamble_Mode bit 2
 */

#define IWL_LINK_QOS_UPDATE_EDCA       IWL_BIT(0)   /* fw/api/mac.h:260 MAC_QOS_FLG_UPDATE_EDCA: the ac[]
                                                     * of a QoS station */
#define IWL_LINK_QOS_TGN               IWL_BIT(1)   /* fw/api/mac.h:261 MAC_QOS_FLG_TGN: HT is enabled */
#define IWL_LINK_CCK_ACK_RATES         0x0F         /* 1, 2, 5.5 and 11 Mbps on both bands: the reference's
                                                     * ack rates carry them where they are never used too
                                                     * (mvm/mac-ctxt.c:385-405) */
#define IWL_LINK_OFDM_RATE_MASK        0x15         /* 6, 12 and 24 Mbps: the mandatory set of a BSS whose
                                                     * basic rates the driver does not know */
#define IWL_LINK_ADDRESS_LENGTH        6            /* an 802.11 address */
#define IWL_LINK_AC_NUM                4            /* the four access categories of ac[] the
                                                     * driver fills; the reference leaves the
                                                     * fifth (AC_NUM) at its default */
#define IWL_IE_SUPPORTED_RATES         1
#define IWL_IE_ERP                     42
#define IWL_IE_EXT_SUPPORTED_RATES     50
#define IWL_IE_HT_CAPABILITIES         45
#define IWL_CAP_SHORT_PREAMBLE         0x0020
#define IWL_CAP_SHORT_SLOT             0x0400
#define IWL_ERP_BARKER_PREAMBLE        0x04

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

/* The first information element of Id in a beacon's or a probe response's elements, its id octet
 * first; NULL when there is none or the elements end inside one */
static inline
const unsigned char *
IwlBssFindIe(
    const unsigned char *Ies,
    unsigned long Length,
    unsigned char Id)
{
    unsigned long Offset = 0;

    while (Offset + 2 <= Length)
    {
        if (Offset + 2 + Ies[Offset + 1] > Length)
            return 0;
        if (Ies[Offset] == Id)
            return Ies + Offset;
        Offset += 2 + Ies[Offset + 1];
    }

    return 0;
}

/* the index of a rate code's value in units of 100 kbit/s among the band's bitrates
 * (iwl-nvm-parse.c:115-129), -1 when the code names none of them */
static inline
int
IwlRateIndex(
    unsigned char Code)
{
    switch (Code & 0x7F)
    {
        case 2: return 0;     /* 1 Mbps */
        case 4: return 1;     /* 2 Mbps */
        case 11: return 2;    /* 5.5 Mbps */
        case 22: return 3;    /* 11 Mbps */
        case 12: return 4;    /* 6 Mbps */
        case 18: return 5;    /* 9 Mbps */
        case 24: return 6;    /* 12 Mbps */
        case 36: return 7;    /* 18 Mbps */
        case 48: return 8;    /* 24 Mbps */
        case 72: return 9;    /* 36 Mbps */
        case 96: return 10;   /* 48 Mbps */
        case 108: return 11;  /* 54 Mbps */
        default: return -1;
    }
}

/* The basic rates of one Supported Rates or Extended Supported Rates element into the two bitmaps
 * (iwl_mvm_ack_rates, mvm/mac-ctxt.c:340-354): a basic rate alone, one whose octet carries the
 * basic mark in its MSB; the lowest basic index of each class is kept for the mandatory rates */
static inline
void
IwlBssRatesElement(
    const unsigned char *Ie,
    unsigned long *Cck,
    unsigned long *Ofdm,
    int *LowestCck,
    int *LowestOfdm)
{
    unsigned long i;
    int Hw;

    for (i = 0; i < Ie[1]; i++)
    {
        if (!(Ie[2 + i] & 0x80))
            continue;
        Hw = IwlRateIndex(Ie[2 + i]);
        if (Hw < 0)
            continue;
        if (Hw >= 4)
        {
            *Ofdm |= IWL_BIT(Hw - 4);
            if (*LowestOfdm > Hw)
                *LowestOfdm = Hw;
        }
        else
        {
            *Cck |= IWL_BIT(Hw);
            if (*LowestCck > Hw)
                *LowestCck = Hw;
        }
    }
}

/* What the driver takes from a BSS's beacon for its link */
typedef struct _IWL_BSS_RATES
{
    unsigned long CckRates;           /* cck_rates: the BSS's basic CCK rates with the mandatory ones */
    unsigned long OfdmRates;          /* ofdm_rates: the BSS's basic OFDM rates with the mandatory ones */
    unsigned short ShortPreamble;     /* cck_short_preamble: the BSS uses the short preamble */
    unsigned short ShortSlot;         /* short_slot: the BSS uses the short slot time */
    int Ht;                           /* the BSS is an HT BSS */
} IWL_BSS_RATES, *PIWL_BSS_RATES;

/*
 * The link's rates and legacy parameters of a BSS from its beacon (mlme.c IwlDoConnect, before the
 * join): the basic rate set as iwl_mvm_ack_rates makes the firmware's two bitmaps
 * (mvm/mac-ctxt.c:325-426: the basic rates of the two rate elements, then every mandatory rate below
 * the lowest basic one of its class, 6 and 1 Mbps always, the CCK rates on both bands), the short
 * preamble from the ERP element's Barker_Preamble_Mode bit when the beacon carries one and from the
 * capability field's Short Preamble bit when it does not, 2.4 GHz alone; the short slot time from the
 * capability field's Short Slot Time bit on 2.4 GHz and always on 5 GHz; HT from an HT Capabilities
 * element.  Ies are the beacon's information elements whole.
 */
static inline
void
IwlBssRates(
    const unsigned char *Ies,
    unsigned long Length,
    unsigned short Capability,
    unsigned long Channel,
    IWL_BSS_RATES *Rates)
{
    const unsigned char *Ie;
    unsigned long Cck = 0, Ofdm = 0;
    int LowestCck = 100, LowestOfdm = 100, Five = Channel > 14;

    Ie = IwlBssFindIe(Ies, Length, IWL_IE_SUPPORTED_RATES);
    if (Ie)
        IwlBssRatesElement(Ie, &Cck, &Ofdm, &LowestCck, &LowestOfdm);
    Ie = IwlBssFindIe(Ies, Length, IWL_IE_EXT_SUPPORTED_RATES);
    if (Ie)
        IwlBssRatesElement(Ie, &Cck, &Ofdm, &LowestCck, &LowestOfdm);

    if (8 < LowestOfdm)
        Ofdm |= IWL_BIT(8 - 4);    /* 24 Mbps */
    if (6 < LowestOfdm)
        Ofdm |= IWL_BIT(6 - 4);    /* 12 Mbps */
    Ofdm |= IWL_BIT(4 - 4);        /* 6 Mbps */
    if (3 < LowestCck)
        Cck |= IWL_BIT(3);         /* 11 Mbps */
    if (2 < LowestCck)
        Cck |= IWL_BIT(2);         /* 5.5 Mbps */
    if (1 < LowestCck)
        Cck |= IWL_BIT(1);         /* 2 Mbps */
    Cck |= IWL_BIT(0);             /* 1 Mbps */

    Rates->CckRates = Cck;
    Rates->OfdmRates = Ofdm;
    Ie = IwlBssFindIe(Ies, Length, IWL_IE_ERP);
    Rates->ShortPreamble = !Five && (Ie && Ie[1] >= 1 ? !(Ie[2] & IWL_ERP_BARKER_PREAMBLE) :
                                      (Capability & IWL_CAP_SHORT_PREAMBLE) != 0);
    Rates->ShortSlot = Five || (Capability & IWL_CAP_SHORT_SLOT) != 0;
    Rates->Ht = IwlBssFindIe(Ies, Length, IWL_IE_HT_CAPABILITIES) != 0;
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
    unsigned long CckRates;          /* the BSS's bitmaps (IwlBssRates); 0 the mandatory rates */
    unsigned long OfdmRates;
    unsigned short ShortPreamble;    /* the BSS's preamble mode, 2.4 GHz alone */
    unsigned short ShortSlot;        /* the BSS's slot time, 2.4 GHz alone */
    int Ht;                          /* the BSS is an HT BSS: MAC_QOS_FLG_TGN */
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
 * action; for a MODIFY the active flag, the legacy rates (the BSS's basic rates as IwlBssRates makes
 * them, the mandatory set when the driver knows none, the four CCK rates on both bands), the short
 * preamble of the BSS on 2.4 GHz alone, the short slot time (5 GHz always, 2.4 GHz the BSS's), no
 * protection, the EDCA defaults in the firmware's order with the QoS update flag and the HT flag for
 * an HT BSS, the beacon interval and the DTIM interval (bi * dtim_period), flags 0 and the modify
 * mask, the caller's: the active flag alone at a join's activation, everything but the active flag
 * after the association.  The fields the reference leaves at zero stay zero: listen_lmac (the
 * command's _VER_1 field, the union's block_tx and modify_bandwidth from _VER_5 and _VER_6), the HE
 * parameters and their flags, ref_bssid_addr and bssid_index (a nontransmitted BSS alone),
 * ibss_bssid_addr, the EHT puncture mask and the NPCA parameters.  Size is the caller's buffer and
 * must be at least IWL_LINK_CMD_SIZE.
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
    IwlLinkPutLe32(Cmd + IWL_LINK_CCK_RATES, P->CckRates ? P->CckRates : IWL_LINK_CCK_ACK_RATES);
    IwlLinkPutLe32(Cmd + IWL_LINK_OFDM_RATES, P->OfdmRates ? P->OfdmRates : IWL_LINK_OFDM_RATE_MASK);
    IwlLinkPutLe32(Cmd + IWL_LINK_SHORT_PREAMBLE, P->ShortPreamble ? 1 : 0);
    IwlLinkPutLe32(Cmd + IWL_LINK_SHORT_SLOT, (Five || P->ShortSlot) ? 1 : 0);
    IwlLinkPutLe32(Cmd + IWL_LINK_PROTECTION, 0);

    IwlLinkPutLe32(Cmd + IWL_LINK_QOS_FLAGS, IWL_LINK_QOS_UPDATE_EDCA | (P->Ht ? IWL_LINK_QOS_TGN : 0));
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
