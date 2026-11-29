/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The join's commands against the reference's layouts at the versions the image declares,
 *              filled as the reference fills them for a station link on channel 48, 20 MHz, without HE,
 *              and for three other BSSs whose beacons carry other basic rates, an ERP element and an
 *              HT capabilities element: every differing byte with its field name, and the payload lines
 *              the driver logs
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
#include "iwlctx.h"

/* The reference's structs, packed as its headers declare them at the pin (the line numbers in the
 * source blocks of iwllink.h and iwlctx.h), named Ref to tell them from the driver's offset tables */
#pragma pack(push, 1)
typedef struct { uint16_t CwMin, CwMax; uint8_t Aifsn, FifosMask; uint16_t EdcaTxop; } REF_AC_QOS;     /* fw/api/mac.h:284-290 */
typedef struct { uint8_t He, HeAp, Eht, Uhr; uint32_t Reserved; } REF_WIFI_GEN;                        /* fw/api/mac-cfg.h:372-378 */
typedef struct { uint8_t IsAssoc, EsrTransitionTimeout; uint16_t MediumSyncDelay, AssocId, Reserved1;
                 uint16_t DataPolicy, Reserved2; uint32_t Ctwin; } REF_CLIENT;                         /* fw/api/mac-cfg.h:301-311 */
typedef struct { uint8_t NdiAddrs[2][8]; uint32_t NdiAddrsCount; } REF_NAN;                           /* fw/api/mac-cfg.h:425-431 */
typedef struct { uint32_t IdAndColor, Action, MacType; uint8_t LocalMldAddr[6];
                 uint16_t ReservedForLocalMldAddr; uint32_t FilterFlags; REF_WIFI_GEN WifiGen;
                 uint32_t NicNotAckEnabled; union { REF_CLIENT Client; REF_NAN Nan; } U; } REF_MAC_CONFIG; /* :454-473, the version 4 */
typedef struct { uint32_t Channel; uint8_t Band, Width, CtrlPos, Reserved; } REF_CHANNEL_INFO;        /* fw/api/phy-ctxt.h:65-71 */
typedef struct { uint32_t IdAndColor, Action; REF_CHANNEL_INFO Ci; uint32_t LmacId;
                 union { uint32_t RxchainInfo; struct { uint8_t SbbBandwidth, SbbCtrlChannelLoc;
                 uint16_t PunctureMask; } Sbb; } U; uint32_t DspCfgFlags; uint8_t SecondaryCtrlChnlLoc;
                 uint8_t Reserved[3]; } REF_PHY_CONTEXT;                                               /* :152-175, the version 6 */
typedef struct { uint32_t Action, LinkId, MacId, PhyId; uint8_t LocalLinkAddr[6];
                 uint16_t ReservedForLocalLinkAddr; uint32_t ModifyMask, Active;
                 union { uint32_t ListenLmac; struct { uint8_t BlockTx, ModifyBandwidth, Reserved1[2]; } V5; } U;
                 uint32_t CckRates, OfdmRates, CckShortPreamble, ShortSlot, ProtectionFlags, QosFlags;
                 REF_AC_QOS Ac[5]; uint8_t HtcTrigBasedPktExt, RandAllocEcwmin, RandAllocEcwmax, NdpFdbkBuffThExp;
                 uint8_t TrigBasedTxf[4][8]; uint32_t Bi, DtimInterval; uint16_t PunctureMask, FrameTimeRtsTh;
                 uint32_t Flags; union { uint32_t FlagsMask; struct { uint8_t Reserved4[3], MaxBssidIndicator; } V9; } V2;
                 uint8_t RefBssidAddr[6]; uint16_t ReservedForRefBssidAddr; uint8_t BssidIndex, BssColor;
                 uint8_t SpecLinkId, UlMuDataDisable; uint8_t IbssBssidAddr[6]; uint16_t ReservedForIbssBssidAddr;
                 uint8_t NpcaParams[8]; REF_AC_QOS PrioEdcaParams; uint32_t Reserved3[4]; } REF_LINK_CONFIG; /* fw/api/mac-cfg.h:690-747, the version 9 */
#pragma pack(pop)

/* the sizes and offsets the reference's headers give, and the driver's offset tables against them */
C_ASSERT(sizeof(REF_AC_QOS) == 8 && sizeof(REF_WIFI_GEN) == 8 && sizeof(REF_CLIENT) == 16 && sizeof(REF_NAN) == 20);
C_ASSERT(sizeof(REF_MAC_CONFIG) == 56 && offsetof(REF_MAC_CONFIG, FilterFlags) == 20 &&
         offsetof(REF_MAC_CONFIG, NicNotAckEnabled) == 32 && offsetof(REF_MAC_CONFIG, U) == 36 &&
         offsetof(REF_MAC_CONFIG, U.Client.AssocId) == 40 && IWL_MAC_CMD_SIZE == 56);
C_ASSERT(IWL_MAC_FILTER_FLAGS == 20 && IWL_MAC_NIC_NOT_ACK == 32 && IWL_MAC_CLIENT_IS_ASSOC == 36 && IWL_MAC_CLIENT_ASSOC_ID == 40);
C_ASSERT(sizeof(REF_PHY_CONTEXT) == 32 && offsetof(REF_PHY_CONTEXT, Ci) == 8 && offsetof(REF_PHY_CONTEXT, Ci.Band) == 12 &&
         offsetof(REF_PHY_CONTEXT, LmacId) == 16 && offsetof(REF_PHY_CONTEXT, U) == 20 && offsetof(REF_PHY_CONTEXT, DspCfgFlags) == 24 &&
         IWL_PHY_CMD_SIZE == 32);
C_ASSERT(IWL_PHY_CHANNEL == 8 && IWL_PHY_BAND == 12 && IWL_PHY_WIDTH == 13 && IWL_PHY_CTRL_POS == 14);
C_ASSERT(sizeof(REF_LINK_CONFIG) == 208 && offsetof(REF_LINK_CONFIG, ModifyMask) == 24 && offsetof(REF_LINK_CONFIG, U) == 32 &&
         offsetof(REF_LINK_CONFIG, CckRates) == 36 && offsetof(REF_LINK_CONFIG, QosFlags) == 56 && offsetof(REF_LINK_CONFIG, Ac) == 60 &&
         offsetof(REF_LINK_CONFIG, Bi) == 136 && offsetof(REF_LINK_CONFIG, Flags) == 148 && offsetof(REF_LINK_CONFIG, V2) == 152 &&
         offsetof(REF_LINK_CONFIG, SpecLinkId) == 166 && offsetof(REF_LINK_CONFIG, NpcaParams) == 176 &&
         offsetof(REF_LINK_CONFIG, Reserved3) == 192 && IWL_LINK_CMD_SIZE == 208);
C_ASSERT(IWL_LINK_MODIFY_MASK == 24 && IWL_LINK_ACTIVE == 28 && IWL_LINK_CCK_RATES == 36 && IWL_LINK_QOS_FLAGS == 56 &&
         IWL_LINK_AC == 60 && IWL_LINK_BI == 136 && IWL_LINK_FLAGS == 148 && IWL_LINK_SPEC_ID == 166);
/* the QoS flag of an HT BSS (fw/api/mac.h:261) and the offsets of the preamble and the slot time */
C_ASSERT(IWL_LINK_QOS_TGN == 0x02 && IWL_LINK_QOS_UPDATE_EDCA == 0x01);
C_ASSERT(IWL_LINK_SHORT_PREAMBLE == 44 && IWL_LINK_SHORT_SLOT == 48 && IWL_LINK_OFDM_RATES == 40);

static unsigned long Le32(const unsigned char *Data)
{
    return (unsigned long)Data[0] | ((unsigned long)Data[1] << 8) | ((unsigned long)Data[2] << 16) |
           ((unsigned long)Data[3] << 24);
}

#define FIELD(s, f) { offsetof(s, f), sizeof(((s *)0)->f), #f }
typedef struct { unsigned long Offset, Size; const char *Name; } REF_FIELD;

static const REF_FIELD LinkFields[] = {
    FIELD(REF_LINK_CONFIG, Action), FIELD(REF_LINK_CONFIG, LinkId), FIELD(REF_LINK_CONFIG, MacId),
    FIELD(REF_LINK_CONFIG, PhyId), FIELD(REF_LINK_CONFIG, LocalLinkAddr), FIELD(REF_LINK_CONFIG, ReservedForLocalLinkAddr),
    FIELD(REF_LINK_CONFIG, ModifyMask), FIELD(REF_LINK_CONFIG, Active),
    { offsetof(REF_LINK_CONFIG, U), 4, "listen_lmac/block_tx,modify_bandwidth" },
    FIELD(REF_LINK_CONFIG, CckRates), FIELD(REF_LINK_CONFIG, OfdmRates), FIELD(REF_LINK_CONFIG, CckShortPreamble),
    FIELD(REF_LINK_CONFIG, ShortSlot), FIELD(REF_LINK_CONFIG, ProtectionFlags), FIELD(REF_LINK_CONFIG, QosFlags),
    FIELD(REF_LINK_CONFIG, Ac), FIELD(REF_LINK_CONFIG, HtcTrigBasedPktExt), FIELD(REF_LINK_CONFIG, RandAllocEcwmin),
    FIELD(REF_LINK_CONFIG, RandAllocEcwmax), FIELD(REF_LINK_CONFIG, NdpFdbkBuffThExp), FIELD(REF_LINK_CONFIG, TrigBasedTxf),
    FIELD(REF_LINK_CONFIG, Bi), FIELD(REF_LINK_CONFIG, DtimInterval), FIELD(REF_LINK_CONFIG, PunctureMask),
    FIELD(REF_LINK_CONFIG, FrameTimeRtsTh), FIELD(REF_LINK_CONFIG, Flags),
    { offsetof(REF_LINK_CONFIG, V2), 4, "flags_mask/max_bssid_indicator" },
    FIELD(REF_LINK_CONFIG, RefBssidAddr), FIELD(REF_LINK_CONFIG, ReservedForRefBssidAddr), FIELD(REF_LINK_CONFIG, BssidIndex),
    FIELD(REF_LINK_CONFIG, BssColor), FIELD(REF_LINK_CONFIG, SpecLinkId), FIELD(REF_LINK_CONFIG, UlMuDataDisable),
    FIELD(REF_LINK_CONFIG, IbssBssidAddr), FIELD(REF_LINK_CONFIG, ReservedForIbssBssidAddr), FIELD(REF_LINK_CONFIG, NpcaParams),
    FIELD(REF_LINK_CONFIG, PrioEdcaParams), FIELD(REF_LINK_CONFIG, Reserved3)
};
static const REF_FIELD MacFields[] = {
    FIELD(REF_MAC_CONFIG, IdAndColor), FIELD(REF_MAC_CONFIG, Action), FIELD(REF_MAC_CONFIG, MacType),
    FIELD(REF_MAC_CONFIG, LocalMldAddr), FIELD(REF_MAC_CONFIG, ReservedForLocalMldAddr), FIELD(REF_MAC_CONFIG, FilterFlags),
    FIELD(REF_MAC_CONFIG, WifiGen), FIELD(REF_MAC_CONFIG, NicNotAckEnabled),
    { offsetof(REF_MAC_CONFIG, U.Client.IsAssoc), 1, "client.is_assoc" },
    { offsetof(REF_MAC_CONFIG, U.Client.EsrTransitionTimeout), 1, "client.esr_transition_timeout" },
    { offsetof(REF_MAC_CONFIG, U.Client.MediumSyncDelay), 2, "client.medium_sync_delay" },
    { offsetof(REF_MAC_CONFIG, U.Client.AssocId), 2, "client.assoc_id" },
    { offsetof(REF_MAC_CONFIG, U.Client.Reserved1), 2, "client.reserved1" },
    { offsetof(REF_MAC_CONFIG, U.Client.DataPolicy), 2, "client.data_policy" },
    { offsetof(REF_MAC_CONFIG, U.Client.Reserved2), 2, "client.reserved2" },
    { offsetof(REF_MAC_CONFIG, U.Client.Ctwin), 4, "client.ctwin" },
    { offsetof(REF_MAC_CONFIG, U) + 16, 4, "client/nan tail" }
};
static const REF_FIELD PhyFields[] = {
    FIELD(REF_PHY_CONTEXT, IdAndColor), FIELD(REF_PHY_CONTEXT, Action), FIELD(REF_PHY_CONTEXT, Ci.Channel),
    FIELD(REF_PHY_CONTEXT, Ci.Band), FIELD(REF_PHY_CONTEXT, Ci.Width), FIELD(REF_PHY_CONTEXT, Ci.CtrlPos),
    FIELD(REF_PHY_CONTEXT, Ci.Reserved), FIELD(REF_PHY_CONTEXT, LmacId),
    { offsetof(REF_PHY_CONTEXT, U), 4, "rxchain_info/sbb" }, FIELD(REF_PHY_CONTEXT, DspCfgFlags),
    FIELD(REF_PHY_CONTEXT, SecondaryCtrlChnlLoc), FIELD(REF_PHY_CONTEXT, Reserved)
};

/* the name of the field the byte at Offset belongs to; the access categories and the HE backoff
 * configuration by entry and member */
static void FieldName(const REF_FIELD *Fields, unsigned long Count, unsigned long Offset, char *Name)
{
    static const char * const AcMembers[] = { "cw_min", "cw_min", "cw_max", "cw_max", "aifsn", "fifos_mask", "edca_txop", "edca_txop" };
    unsigned long i;

    for (i = 0; i < Count; i++)
        if (Offset >= Fields[i].Offset && Offset < Fields[i].Offset + Fields[i].Size)
        {
            if (Fields[i].Size == 40 || Fields[i].Size == 32)
                sprintf(Name, "%s[%lu].%s", Fields[i].Name, (Offset - Fields[i].Offset) / 8, AcMembers[(Offset - Fields[i].Offset) % 8]);
            else if (Fields[i].Size == 8 && Fields[i].Offset == offsetof(REF_LINK_CONFIG, PrioEdcaParams))
                strcpy(Name, "prio_edca_params");
            else
                strcpy(Name, Fields[i].Name);
            return;
        }
    sprintf(Name, "+%lu", Offset);
}

typedef struct { unsigned long Offset; unsigned char Ours, Ref; } REF_DIFF;

/* every differing byte with its field name; the differences found, up to Max */
static unsigned long Diff(const unsigned char *Ours, const unsigned char *Ref, unsigned long Length,
                          const REF_FIELD *Fields, unsigned long Count, const char *What, REF_DIFF *Found, unsigned long Max)
{
    unsigned long i, n = 0;

    for (i = 0; i < Length; i++)
        if (Ours[i] != Ref[i])
        {
            char Name[64];

            FieldName(Fields, Count, i, Name);
            printf("%s +%03lu %-22s ours 0x%02x reference 0x%02x\n", What, i, Name, Ours[i], Ref[i]);
            if (n < Max)
            {
                Found[n].Offset = i;
                Found[n].Ours = Ours[i];
                Found[n].Ref = Ref[i];
            }
            n++;
        }
    return n;
}

static const REF_DIFF None[1] = { { 0, 0, 0 } };       /* no difference expected */

/* the differences of a command are the expected ones, in order and value */
static void Compare(const char *What, const unsigned char *Ours, const unsigned char *Ref, unsigned long Length,
                    const REF_FIELD *Fields, unsigned long Count, const REF_DIFF *Expected, unsigned long ExpectedCount)
{
    REF_DIFF Found[64];
    unsigned long n = Diff(Ours, Ref, Length, Fields, Count, What, Found, 64);
    unsigned long i;

    assert(n == ExpectedCount);
    for (i = 0; i < n; i++)
        assert(Found[i].Offset == Expected[i].Offset && Found[i].Ours == Expected[i].Ours && Found[i].Ref == Expected[i].Ref);
    printf("%s: %lu of %lu bytes differ from the reference's command\n", What, n, Length);
}

/* the payload lines the driver logs (trans.c IwlLogCommandPayload), the group and the id of the header */
static void PrintPayload(const char *What, unsigned Group, unsigned Command, const unsigned char *Data, unsigned long Length)
{
    unsigned long Offset, i, n;

    for (Offset = 0; Offset < Length; Offset += 16)
    {
        n = Length - Offset < 16 ? Length - Offset : 16;
        printf("IWLBE: cmd payload %02x:%02x +%03lu:", Group, Command, Offset);
        for (i = 0; i < n; i++)
            printf(" %02x", Data[Offset + i]);
        printf("\n");
    }
    printf("  (%s)\n", What);
}

static const unsigned char Address[6] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15 };

/* The four BSSs of this test: their beacons' rate, ERP and HT elements and their capability fields.
 * A: channel 48, basic 6, 12 and 24 Mbps, no ERP element (none on 5 GHz: no CTS protection nor short
 *    preamble, mac-ctxt.c:441-442, link.c:140), no HT (20 MHz without HT: no MAC_QOS_FLG_TGN,
 *    mac-ctxt.c:504-505), the BSS of the first test
 * B: channel 48, basic 12, 24, 48 and 54 Mbps (the 54 in the extended element), an HT capabilities
 *    element: an HT BSS
 * C: channel 6, basic 1, 2, 5.5, 11, 6 and 12 Mbps, an ERP element without the Barker bit (the short
 *    preamble) and the short slot time in the capability field
 * D: channel 6, basic 2, 11 and 48 Mbps alone, an ERP element with the Barker bit (the long
 *    preamble) and no short slot time */
static const unsigned char IesA[] = {
    0x01, 0x08, 0x8c, 0x12, 0x98, 0x24, 0xb0, 0x48, 0x60, 0x6c,                /* rates: 6, 12, 24 basic */
};
static const unsigned char IesB[] = {
    0x01, 0x07, 0x0c, 0x12, 0x98, 0x24, 0xb0, 0x30, 0xe0,                      /* rates: 12, 24, 48 basic */
    0x2d, 0x1a, 0x2c, 0x01, 0x03, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,            /* HT capabilities, 26 bytes */
    0x32, 0x04, 0xec, 0x0c, 0x18, 0x30,                                          /* extended rates: 54 basic */
};
static const unsigned char IesC[] = {
    0x01, 0x08, 0x82, 0x84, 0x8b, 0x96, 0x8c, 0x12, 0x98, 0x24,                /* rates: 1, 2, 5.5, 11, 6, 12 basic */
    0x2a, 0x01, 0x00,                                                            /* ERP: neither protection nor Barker */
};
static const unsigned char IesD[] = {
    0x01, 0x08, 0x84, 0x96, 0x30, 0xe0, 0x0c, 0x12, 0x18, 0x48,                /* rates: 2, 11, 48 basic */
    0x2a, 0x01, 0x04,                                                            /* ERP: Barker preamble mode */
};
#define CAP_A 0x0011   /* ESS, privacy: the short slot bit is the band's, 5 GHz */
#define CAP_B 0x0011
#define CAP_C 0x0431   /* ESS, privacy, short preamble, short slot time, QoS */
#define CAP_D 0x0011   /* ESS, privacy: long slot, and the ERP element says Barker */
/* the HT element of B is 28 bytes with its header, so the extended element follows it whole */
C_ASSERT(sizeof(IesB) == 9 + 28 + 6);

/* the first element of Id among Ies, as the driver's IwlBssFindIe walks them */
static const unsigned char *RefFindIe(const unsigned char *Ies, unsigned long Length, unsigned char Id)
{
    unsigned long Offset = 0;

    while (Offset + 2 <= Length)
    {
        if (Offset + 2 + Ies[Offset + 1] > Length)
            return NULL;
        if (Ies[Offset] == Id)
            return Ies + Offset;
        Offset += 2 + Ies[Offset + 1];
    }
    return NULL;
}

/* iwl_mvm_ack_rates (mvm/mac-ctxt.c:325-426) over the BSS's basic rates as mac80211 hands them to
 * the link: every rate octet with the basic mark, through the band's bitrates (iwl-nvm-parse.c:115-129,
 * the index 0 to 3 of the CCK rates and 4 to 11 of the OFDM ones), then the mandatory rates below the
 * lowest basic one of the class, 6 and 1 Mbps always; written here from the reference, apart from the
 * driver's IwlBssRates */
static void RefAckRates(const unsigned char *Ies, unsigned long Length, uint32_t *CckRates, uint32_t *OfdmRates)
{
    static const unsigned char Ids[2] = { 1, 50 };
    unsigned long k, i;
    uint32_t cck = 0, ofdm = 0;
    int lowest_ofdm = 100, lowest_cck = 100;

    for (k = 0; k < 2; k++)
    {
        const unsigned char *Ie = RefFindIe(Ies, Length, Ids[k]);

        if (!Ie)
            continue;
        for (i = 0; i < Ie[1]; i++)
        {
            int hw = -1;

            if (!(Ie[2 + i] & 0x80))
                continue;
            switch (Ie[2 + i] & 0x7f)
            {
                case 2: hw = 0; break;   case 4: hw = 1; break;   case 11: hw = 2; break;  case 22: hw = 3; break;
                case 12: hw = 4; break;  case 18: hw = 5; break;  case 24: hw = 6; break;  case 36: hw = 7; break;
                case 48: hw = 8; break;  case 72: hw = 9; break;  case 96: hw = 10; break; case 108: hw = 11; break;
                default: break;
            }
            if (hw < 0)
                continue;
            if (hw >= 4)
            {
                ofdm |= 1u << (hw - 4);
                if (lowest_ofdm > hw)
                    lowest_ofdm = hw;
            }
            else
            {
                cck |= 1u << hw;
                if (lowest_cck > hw)
                    lowest_cck = hw;
            }
        }
    }
    if (8 < lowest_ofdm)
        ofdm |= 1u << (8 - 4);
    if (6 < lowest_ofdm)
        ofdm |= 1u << (6 - 4);
    ofdm |= 1u << 0;                  /* 6 Mbps: index 4 less IWL_FIRST_OFDM_RATE */
    if (3 < lowest_cck)
        cck |= 1u << 3;
    if (2 < lowest_cck)
        cck |= 1u << 2;
    if (1 < lowest_cck)
        cck |= 1u << 1;
    cck |= 1u << 0;
    *CckRates = cck;
    *OfdmRates = ofdm;
}

/* iwl_mvm_link_changed (mvm/link.c:73-243) for the station link on the BSS's channel: every field it
 * fills for a MODIFY, the mask and the active flag as its callers pass them (link.c:132, :231); the
 * rates from the BSS's basic set, cck_short_preamble and short_slot as mac80211 sets use_short_preamble
 * and use_short_slot from the BSS (the ERP element's Barker bit when there is one, else the capability's
 * short preamble bit, on 2.4 GHz; the capability's short slot bit on 2.4 GHz, always on 5 GHz), the QoS
 * flag with MAC_QOS_FLG_TGN for an HT BSS (mac-ctxt.c:504-505).  The access categories through
 * mac80211_ac_to_ucode_ac (mvm/utils.c:191-201), the fifos of the BZ family (mvm/mvm.h:1613-1621,
 * mac-ctxt.c:35-40, fw/api/txq.h:69-73: BK 0, BE 1, VI 2, VO 3), the EDCA parameters as mac80211's
 * defaults (not in the reference set) and the txop in microseconds (mac-ctxt.c:491-498) */
static void RefLinkFill(REF_LINK_CONFIG *C, uint32_t Mask, uint32_t Active, unsigned long Channel,
                        const unsigned char *Ies, unsigned long Length, uint16_t Capability)
{
    /* mac80211's EDCA defaults by its access category VO, VI, BE, BK (the cw, the aifs, the txop in
     * mac80211 units of 32 microseconds), as iwl_mvm_set_fw_qos_params reads them from queue_params */
    static const uint16_t CwMin[4] = { 3, 7, 15, 15 }, CwMax[4] = { 7, 15, 1023, 1023 }, Txop[4] = { 47, 94, 0, 0 };
    static const uint8_t Aifsn[4] = { 2, 2, 3, 7 };
    static const int UcodeAc[4] = { 3, 2, 1, 0 };     /* mac80211_ac_to_ucode_ac: VO 3, VI 2, BE 1, BK 0 */
    const unsigned char *Erp = RefFindIe(Ies, Length, 42);
    int i, five = Channel > 14;

    memset(C, 0, sizeof(*C));
    C->Action = IWL_FW_CTXT_ACTION_MODIFY;
    C->LinkId = 0;                       /* the fw link id of the first link (link.c:24-33) */
    C->MacId = 0;
    C->PhyId = 0;                        /* the first PHY context (link.c:123-125) */
    memcpy(C->LocalLinkAddr, Address, 6);
    C->ModifyMask = Mask;
    C->Active = Active;
    RefAckRates(Ies, Length, &C->CckRates, &C->OfdmRates);     /* mac-ctxt.c:378-405, link.c:138-139 */
    C->CckShortPreamble = !five && (Erp ? !(Erp[2] & 0x04) : (Capability & 0x0020) != 0);   /* link.c:140 */
    C->ShortSlot = five || (Capability & 0x0400) != 0;        /* link.c:141 */
    C->ProtectionFlags = 0;
    C->QosFlags = 0x01 | (RefFindIe(Ies, Length, 45) ? 0x02 : 0);   /* MAC_QOS_FLG_UPDATE_EDCA, MAC_QOS_FLG_TGN */
    for (i = 0; i < 4; i++)
    {
        C->Ac[UcodeAc[i]].CwMin = CwMin[i];
        C->Ac[UcodeAc[i]].CwMax = CwMax[i];
        C->Ac[UcodeAc[i]].Aifsn = Aifsn[i];
        C->Ac[UcodeAc[i]].FifosMask = (uint8_t)(1u << UcodeAc[i]);
        C->Ac[UcodeAc[i]].EdcaTxop = (uint16_t)(Txop[i] * 32);
    }
    C->Bi = 100;                         /* link.c:153-154 */
    C->DtimInterval = 100 * 1;
    C->SpecLinkId = 0;                   /* link.c:235 */
}

/* iwl_mvm_mld_mac_ctxt_cmd_sta (mvm/mld-mac.c:97-148) with the common part (:25-83): multicast frames, beacons
 * while the MAC is not associated (:112, :135), is_assoc and the AID (:118-138), no HE for the link, the
 * type FW_MAC_TYPE_BSS_STA; nic_not_ack_enabled the inverse of the device's own ACK-enabled capability
 * (mld-mac.c:53-54, mac80211.c:2400-2413): the station's HE capability of iwl-nvm-parse.c:563-576
 * carries 32BIT_BA_BITMAP alone in mac_cap_info[2], no ACK_EN, so the field is 1 */
static void RefMacFill(REF_MAC_CONFIG *C, uint32_t Action, int Associated, uint16_t Aid)
{
    memset(C, 0, sizeof(*C));
    C->IdAndColor = 0;
    C->Action = Action;
    C->MacType = IWL_MAC_TYPE_BSS_STA;
    memcpy(C->LocalMldAddr, Address, 6);
    C->FilterFlags = Associated ? 0x04 : (0x04 | 0x08);
    C->NicNotAckEnabled = 1;
    C->U.Client.IsAssoc = (uint8_t)Associated;
    C->U.Client.AssocId = Aid;
}

/* iwl_mvm_phy_ctxt_apply at _VER_6 (mvm/phy-ctxt.c:202-255): the header (:69-76) and the data (:137-153):
 * lmac_id 0 without CDB support, the channel info of mvm/mvm.h:2568-2600 for channel 48 on 5 GHz at 20 MHz */
static void RefPhyFill(REF_PHY_CONTEXT *C, uint32_t Action)
{
    memset(C, 0, sizeof(*C));
    C->IdAndColor = 0;
    C->Action = Action;
    C->Ci.Channel = 48;
    C->Ci.Band = 0;                      /* PHY_BAND_5 */
    C->Ci.Width = 0;                     /* IWL_PHY_CHANNEL_MODE20 */
    C->Ci.CtrlPos = 0;
    C->LmacId = 0;
}

/* the driver's LINK_CONFIG MODIFY (mac.c IwlSendLink) for the BSS: its rates from IwlBssRates of
 * its beacon (mlme.c IwlDoConnect), the command from IwlLinkConfigBuild */
static void OursLink(unsigned char *Cmd, unsigned long Mask, unsigned long Channel,
                     const unsigned char *Ies, unsigned long Length, unsigned short Capability)
{
    IWL_LINK_PARAMS P;
    IWL_BSS_RATES Rates;

    IwlBssRates(Ies, Length, Capability, Channel, &Rates);
    memset(&P, 0, sizeof(P));
    P.Action = IWL_FW_CTXT_ACTION_MODIFY;
    P.LinkId = 0;
    P.MacId = 0;
    P.PhyId = 0;
    P.Address = Address;
    P.ModifyMask = Mask;
    P.Active = 1;
    P.Channel = Channel;
    P.BeaconInterval = 100;
    P.DtimPeriod = 1;
    P.CckRates = Rates.CckRates;
    P.OfdmRates = Rates.OfdmRates;
    P.ShortPreamble = Rates.ShortPreamble;
    P.ShortSlot = Rates.ShortSlot;
    P.Ht = Rates.Ht;
    memset(Cmd, 0xA5, IWL_LINK_CMD_SIZE);
    IwlLinkConfigBuild(Cmd, IWL_LINK_CMD_SIZE, &P);
}

/* the join's LINK_CONFIG (mac.c IwlVifJoin): the link made active with the active flag alone in the mask,
 * the one mask by which the reference changes a link's state (mvm/link.c:91-116, :240-241); the caller
 * that activates a station link in the MLD API is in mvm/mld.c, which is not in the reference set, so
 * the mask is taken from link.c's own handling of the bit and the bytes from link_changed's fill */
static void TestJoinLink(void)
{
    REF_LINK_CONFIG Ref;
    unsigned char Ours[IWL_LINK_CMD_SIZE];

    OursLink(Ours, IWL_LINK_MODIFY_ACTIVE, 48, IesA, sizeof(IesA), CAP_A);
    RefLinkFill(&Ref, 0x01, 1, 48, IesA, sizeof(IesA), CAP_A);
    Compare("join LINK_CONFIG MODIFY (the activation)", Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE,
            LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]), None, 0);
    PrintPayload("ours, the join's LINK_CONFIG MODIFY as the next log carries it", 3, IWL_CMD_LINK_CONFIG, Ours, IWL_LINK_CMD_SIZE);

    /* the diff sees a byte: a copy of ours with its ofdm rates changed reports them */
    memcpy((unsigned char *)&Ref, Ours, IWL_LINK_CMD_SIZE);
    ((unsigned char *)&Ref)[40] ^= 1;
    Diff(Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE, LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]),
         "self-check", NULL, 0);
    assert(Ours[40] == 0x15);
}

/* The link's rates, preamble mode, slot time and HT flag are the BSS's (IwlBssRates of the beacon):
 * the four BSSs against the reference's fill, and the bytes that tell them apart: the basic rate
 * set, the ERP element's Barker bit, the capability field's short slot bit and the HT element */
static void TestBssRates(void)
{
    static const struct { const char *What; unsigned long Channel; const unsigned char *Ies; unsigned long Length;
                          uint16_t Capability; uint32_t Cck, Ofdm, Preamble, Slot, Qos; } Bss[] = {
        { "A: channel 48, basic 6 12 24", 48, IesA, sizeof(IesA), CAP_A, 0x0F, 0x15, 0, 1, 0x01 },
        { "B: channel 48, basic 12 24 48 54, HT", 48, IesB, sizeof(IesB), CAP_B, 0x0F, 0xD5, 0, 1, 0x03 },
        { "C: channel 6, basic 1 2 5.5 11 6 12, short preamble, short slot", 6, IesC, sizeof(IesC), CAP_C, 0x0F, 0x05, 1, 1, 0x01 },
        { "D: channel 6, basic 2 11 48, Barker preamble, long slot", 6, IesD, sizeof(IesD), CAP_D, 0x0B, 0x55, 0, 0, 0x01 }
    };
    REF_LINK_CONFIG Ref;
    unsigned char Ours[IWL_LINK_CMD_SIZE];
    unsigned long i;

    for (i = 0; i < sizeof(Bss) / sizeof(Bss[0]); i++)
    {
        OursLink(Ours, IWL_LINK_MODIFY_ACTIVE | IWL_LINK_MODIFY_RATES, Bss[i].Channel, Bss[i].Ies, Bss[i].Length, Bss[i].Capability);
        RefLinkFill(&Ref, IWL_LINK_MODIFY_ACTIVE | IWL_LINK_MODIFY_RATES, 1, Bss[i].Channel, Bss[i].Ies, Bss[i].Length, Bss[i].Capability);
        Compare(Bss[i].What, Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE,
                LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]), None, 0);
        printf("  cck 0x%02lx ofdm 0x%02lx preamble %lu slot %lu qos 0x%02lx (expected cck 0x%02x ofdm 0x%02x)\n",
               Le32(Ours + IWL_LINK_CCK_RATES), Le32(Ours + IWL_LINK_OFDM_RATES), Le32(Ours + IWL_LINK_SHORT_PREAMBLE),
               Le32(Ours + IWL_LINK_SHORT_SLOT), Le32(Ours + IWL_LINK_QOS_FLAGS), Bss[i].Cck, Bss[i].Ofdm);
        assert(Le32(Ours + IWL_LINK_CCK_RATES) == Bss[i].Cck && Le32(Ours + IWL_LINK_OFDM_RATES) == Bss[i].Ofdm);
        assert(Le32(Ours + IWL_LINK_SHORT_PREAMBLE) == Bss[i].Preamble && Le32(Ours + IWL_LINK_SHORT_SLOT) == Bss[i].Slot);
        assert(Le32(Ours + IWL_LINK_QOS_FLAGS) == Bss[i].Qos);
    }

    /* the sets tell each other apart through the command's bytes alone: A against B in the ofdm rates
     * and the QoS flag, C against D in every one of the five fields */
    {
        unsigned char A[IWL_LINK_CMD_SIZE], B[IWL_LINK_CMD_SIZE], C[IWL_LINK_CMD_SIZE], D[IWL_LINK_CMD_SIZE];

        OursLink(A, IWL_LINK_MODIFY_ACTIVE, 48, IesA, sizeof(IesA), CAP_A);
        OursLink(B, IWL_LINK_MODIFY_ACTIVE, 48, IesB, sizeof(IesB), CAP_B);
        OursLink(C, IWL_LINK_MODIFY_ACTIVE, 6, IesC, sizeof(IesC), CAP_C);
        OursLink(D, IWL_LINK_MODIFY_ACTIVE, 6, IesD, sizeof(IesD), CAP_D);
        assert(A[IWL_LINK_OFDM_RATES] != B[IWL_LINK_OFDM_RATES] && A[IWL_LINK_QOS_FLAGS] != B[IWL_LINK_QOS_FLAGS]);
        assert(C[IWL_LINK_CCK_RATES] != D[IWL_LINK_CCK_RATES] && C[IWL_LINK_OFDM_RATES] != D[IWL_LINK_OFDM_RATES]);
        assert(C[IWL_LINK_SHORT_PREAMBLE] != D[IWL_LINK_SHORT_PREAMBLE] && C[IWL_LINK_SHORT_SLOT] != D[IWL_LINK_SHORT_SLOT]);
        /* the old fixed fill, cck 0x0f and ofdm 0x15 for every BSS, is A's answer alone */
        {
            IWL_BSS_RATES Rates;

            IwlBssRates(IesA, sizeof(IesA), CAP_A, 48, &Rates);
            assert(Rates.OfdmRates == 0x15 && Rates.Ht == 0 && Rates.ShortSlot == 1 && Rates.ShortPreamble == 0);
            IwlBssRates(IesD, sizeof(IesD), CAP_D, 6, &Rates);
            assert(Rates.OfdmRates != 0x15 && Rates.CckRates != 0x0F);
        }
    }
}

/* the LINK_CONFIG after the association (mac.c IwlVifAssociated): everything but the active flag, as the
 * reference sends it at the ASSOC state (mvm/mac80211.c:3845-3848), the HE parameters dropped for a link
 * without HE (link.c:157-161) and the EHT parameters for a PHY context command of version 6 (link.c:191-207):
 * 0x5e, the active flag written though the mask does not cover it (link.c:132) */
static void TestAfterLink(void)
{
    REF_LINK_CONFIG Ref;
    unsigned char Ours[IWL_LINK_CMD_SIZE];

    OursLink(Ours, IWL_LINK_MODIFY_RATES | IWL_LINK_MODIFY_PROTECT | IWL_LINK_MODIFY_QOS |
             IWL_LINK_MODIFY_BEACON | IWL_LINK_MODIFY_BSS_COLOR_DIS, 48, IesB, sizeof(IesB), CAP_B);
    RefLinkFill(&Ref, 0x5e, 1, 48, IesB, sizeof(IesB), CAP_B);
    Compare("LINK_CONFIG MODIFY after the association (B: HT, basic 12 24 48 54)", Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE,
            LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]), None, 0);
    PrintPayload("ours, the LINK_CONFIG MODIFY after the association", 3, IWL_CMD_LINK_CONFIG, Ours, IWL_LINK_CMD_SIZE);
}

static void OursMac(unsigned char *Cmd, unsigned long Action, int Associated, unsigned short Aid)
{
    IWL_MAC_PARAMS P;

    P.Action = Action;
    P.IdAndColor = 0;
    P.Address = Address;
    P.Associated = Associated;
    P.Aid = Aid;
    memset(Cmd, 0xA5, IWL_MAC_CMD_SIZE);
    IwlMacConfigBuild(Cmd, IWL_MAC_CMD_SIZE, &P);
}

static void TestMacAndPhy(void)
{
    REF_MAC_CONFIG RefMac;
    REF_PHY_CONTEXT RefPhy;
    unsigned char Ours[IWL_MAC_CMD_SIZE];

    /* the MAC context at the join (mac.c IwlVifJoin): the station's context not associated, and
     * nic_not_ack_enabled 1 as the reference sends it for this device */
    OursMac(Ours, IWL_FW_CTXT_ACTION_MODIFY, 0, 0);
    RefMacFill(&RefMac, IWL_FW_CTXT_ACTION_MODIFY, 0, 0);
    Compare("MAC_CONFIG MODIFY at the join", Ours, (const unsigned char *)&RefMac, IWL_MAC_CMD_SIZE,
            MacFields, sizeof(MacFields) / sizeof(MacFields[0]), None, 0);
    PrintPayload("ours, the MAC_CONFIG MODIFY at the join", 3, IWL_CMD_MAC_CONFIG, Ours, IWL_MAC_CMD_SIZE);
    assert(Le32(Ours + IWL_MAC_NIC_NOT_ACK) == 1);

    /* the PHY context on channel 48 (mac.c IwlVifJoin): the driver modifies the context it added at
     * the start, the reference adds one per channel context; the bytes differ in the action alone */
    {
        IWL_PHY_PARAMS P;
        unsigned char Phy[IWL_PHY_CMD_SIZE];

        P.Action = IWL_FW_CTXT_ACTION_MODIFY;
        P.IdAndColor = 0;
        P.Channel = 48;
        memset(Phy, 0xA5, sizeof(Phy));
        IwlPhyContextBuild(Phy, sizeof(Phy), &P);
        RefPhyFill(&RefPhy, IWL_FW_CTXT_ACTION_MODIFY);
        Compare("PHY_CONTEXT MODIFY on channel 48", Phy, (const unsigned char *)&RefPhy, IWL_PHY_CMD_SIZE,
                PhyFields, sizeof(PhyFields) / sizeof(PhyFields[0]), None, 0);
        PrintPayload("ours, the PHY_CONTEXT MODIFY on channel 48", 1, IWL_CMD_PHY_CONTEXT, Phy, IWL_PHY_CMD_SIZE);
    }
}

static void TestSessionProtect(void)
{
    unsigned char Cmd[IWL_SESSION_CMD_SIZE];
    unsigned char Expected[16] = { 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0x84, 0x03, 0, 0 };
    static const unsigned char Zero[8] = { 0 };

    /* mvm/time-event.c:1425-1430: the link's fw id 0, ADD 1, SESSION_PROTECT_CONF_ASSOC 0, 900 TU = 0x384;
     * the rest of the driver's 24-byte command stays zero */
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlSessionProtectBuild(Cmd, sizeof(Cmd), 0, 900);
    assert(memcmp(Cmd, Expected, 16) == 0 && memcmp(Cmd + 16, Zero, 8) == 0);
    PrintPayload("ours, the SESSION_PROTECTION_CMD of the join", 3, IWL_CMD_SESSION_PROTECTION, Cmd, 16);

    /* the end (mac.c IwlEndSession): mvm/time-event.c:740-761 iwl_mvm_cancel_session_protection sends
     * id_and_color the link, FW_CTXT_ACTION_REMOVE 3 (fw/api/context.h:40-45), conf_id
     * SESSION_PROTECT_CONF_ASSOC 0, and the designated initializer leaves duration_tu, repetition_count
     * and interval zero: the whole struct iwl_session_prot_cmd of 24 bytes (fw/api/time-event.h:483-492);
     * the two words differ from the join's command and nothing else does */
    {
        unsigned char End[IWL_SESSION_CMD_SIZE];
        static const unsigned char ExpectedEnd[IWL_SESSION_CMD_SIZE] = { 0, 0, 0, 0, 3, 0, 0, 0 };
        unsigned long i;

        C_ASSERT(IWL_SESSION_CMD_SIZE == 24);
        memset(End, 0xA5, sizeof(End));
        IwlSessionProtectEnd(End, sizeof(End), 0);
        assert(memcmp(End, ExpectedEnd, 8) == 0 && memcmp(End + 8, Zero, 8) == 0 && memcmp(End + 16, Zero, 8) == 0);
        assert(End[4] != Cmd[4] && End[4] == IWL_FW_CTXT_ACTION_REMOVE && Le32(Cmd + 4) == IWL_FW_CTXT_ACTION_ADD);
        /* a short buffer stays zero over its length and nothing else is written */
        memset(End, 0xA5, sizeof(End));
        IwlSessionProtectEnd(End, IWL_SESSION_CMD_SIZE - 1, 0);
        for (i = 0; i < IWL_SESSION_CMD_SIZE - 1; i++)
            assert(End[i] == 0);
        assert(End[IWL_SESSION_CMD_SIZE - 1] == 0xA5);
        PrintPayload("ours, the SESSION_PROTECTION_CMD that ends it", 3, IWL_CMD_SESSION_PROTECTION, ExpectedEnd, 16);
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    TestJoinLink();
    TestBssRates();
    TestAfterLink();
    TestMacAndPhy();
    TestSessionProtect();
    printf("iwlbe join: 5 tests passed\n");
    return 0;
}
