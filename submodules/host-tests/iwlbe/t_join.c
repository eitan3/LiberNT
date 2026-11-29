/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The join's commands against the reference's layouts at the versions the image declares,
 *              filled as the reference fills them for a station link on channel 48, 20 MHz, without HE:
 *              every differing byte with its field name, and the payload lines the driver logs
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

/* iwl_mvm_link_changed (mvm/link.c:73-243) for the station link on channel 48: every field it fills for a
 * MODIFY, the mask and the active flag as its callers pass them (link.c:132, :231).  The BSS: QoS, beacon
 * interval 100 TU, DTIM period 1, basic rates 6, 12 and 24 Mbps, no ERP element on 5 GHz (no CTS protection
 * nor short preamble: mac-ctxt.c:441-442, link.c:140), no HT (the channel 20 MHz without HT: no
 * MAC_QOS_FLG_TGN, mac-ctxt.c:504-505), no HE (the HE block is skipped, link.c:157-161).  The access
 * categories through mac80211_ac_to_ucode_ac (mvm/utils.c:191-201), the fifos of the BZ family
 * (mvm/mvm.h:1613-1621, mvm/mac-ctxt.c:35-40, fw/api/txq.h:69-73: BK 0, BE 1, VI 2, VO 3), the EDCA
 * parameters as mac80211's defaults (not in the reference set) and the txop in microseconds (mac-ctxt.c:491-498) */
static void RefLinkFill(REF_LINK_CONFIG *C, uint32_t Mask, uint32_t Active)
{
    /* mac80211's EDCA defaults by its access category VO, VI, BE, BK (the cw, the aifs, the txop in
     * mac80211 units of 32 microseconds), as iwl_mvm_set_fw_qos_params reads them from queue_params */
    static const uint16_t CwMin[4] = { 3, 7, 15, 15 }, CwMax[4] = { 7, 15, 1023, 1023 }, Txop[4] = { 47, 94, 0, 0 };
    static const uint8_t Aifsn[4] = { 2, 2, 3, 7 };
    static const int UcodeAc[4] = { 3, 2, 1, 0 };     /* mac80211_ac_to_ucode_ac: VO 3, VI 2, BE 1, BK 0 */
    int i;

    memset(C, 0, sizeof(*C));
    C->Action = IWL_FW_CTXT_ACTION_MODIFY;
    C->LinkId = 0;                       /* the fw link id of the first link (link.c:24-33) */
    C->MacId = 0;
    C->PhyId = 0;                        /* the first PHY context (link.c:123-125) */
    memcpy(C->LocalLinkAddr, Address, 6);
    C->ModifyMask = Mask;
    C->Active = Active;
    C->CckRates = 0x0F;                  /* mac-ctxt.c:398-405: the four CCK rates, on 5 GHz too */
    C->OfdmRates = 0x15;                 /* the basic rates with the mandatory 6, 12, 24 Mbps (:378-383) */
    C->CckShortPreamble = 0;
    C->ShortSlot = 1;
    C->ProtectionFlags = 0;
    C->QosFlags = 0x01;                  /* MAC_QOS_FLG_UPDATE_EDCA */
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
 * (mvm/mac80211.c:2400-2413), which the cfg files of the reference set do not declare */
static void RefMacFill(REF_MAC_CONFIG *C, uint32_t Action, int Associated, uint16_t Aid, uint32_t NicNotAck)
{
    memset(C, 0, sizeof(*C));
    C->IdAndColor = 0;
    C->Action = Action;
    C->MacType = IWL_MAC_TYPE_BSS_STA;
    memcpy(C->LocalMldAddr, Address, 6);
    C->FilterFlags = Associated ? 0x04 : (0x04 | 0x08);
    C->NicNotAckEnabled = NicNotAck;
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

static void OursLink(unsigned char *Cmd, unsigned long Mask, unsigned long Channel)
{
    IWL_LINK_PARAMS P;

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
    memset(Cmd, 0xA5, IWL_LINK_CMD_SIZE);
    IwlLinkConfigBuild(Cmd, IWL_LINK_CMD_SIZE, &P);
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

/* the join's LINK_CONFIG (mac.c IwlVifJoin): the active flag, the rates, the protection and the QoS
 * parameters in the mask; the reference's activation before the authentication carries the active flag
 * alone (mvm/link.c:91-116, :240-241: the one mask that changes the link's state) */
static void TestJoinLink(void)
{
    REF_LINK_CONFIG Ref;
    unsigned char Ours[IWL_LINK_CMD_SIZE];
    static const REF_DIFF Expected[] = {
        { 24, 0x0f, 0x01 },                 /* modify_mask */
        { 36, 0x00, 0x0f }                  /* cck_rates */
    };

    OursLink(Ours, IWL_LINK_MODIFY_ACTIVE | IWL_LINK_MODIFY_RATES | IWL_LINK_MODIFY_PROTECT | IWL_LINK_MODIFY_QOS, 48);
    RefLinkFill(&Ref, 0x01, 1);
    Compare("join LINK_CONFIG MODIFY (the activation)", Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE,
            LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]), Expected, 2);
    PrintPayload("ours, the join's LINK_CONFIG MODIFY as the next log carries it", 3, IWL_CMD_LINK_CONFIG, Ours, IWL_LINK_CMD_SIZE);

    /* the diff sees a byte: a copy of ours with its ofdm rates changed reports them */
    memcpy((unsigned char *)&Ref, Ours, IWL_LINK_CMD_SIZE);
    ((unsigned char *)&Ref)[40] ^= 1;
    Diff(Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE, LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]),
         "self-check", NULL, 0);
    assert(Ours[40] == 0x15);
}

/* the LINK_CONFIG after the association (mac.c IwlVifAssociated): the beacon timing alone; the reference
 * sends everything but the active flag at the ASSOC state (mvm/mac80211.c:3845-3848), the HE parameters
 * dropped for a link without HE (link.c:157-161) and the EHT parameters for a PHY context command of
 * version 6 (link.c:191-207): 0x5e, the active flag written though the mask does not cover it (link.c:132) */
static void TestAfterLink(void)
{
    REF_LINK_CONFIG Ref;
    unsigned char Ours[IWL_LINK_CMD_SIZE];
    static const REF_DIFF Expected[] = {
        { 24, 0x10, 0x5e },                 /* modify_mask */
        { 36, 0x00, 0x0f }                  /* cck_rates */
    };

    OursLink(Ours, IWL_LINK_MODIFY_BEACON, 48);
    RefLinkFill(&Ref, 0x5e, 1);
    Compare("LINK_CONFIG MODIFY after the association", Ours, (const unsigned char *)&Ref, IWL_LINK_CMD_SIZE,
            LinkFields, sizeof(LinkFields) / sizeof(LinkFields[0]), Expected, 2);
    PrintPayload("ours, the LINK_CONFIG MODIFY after the association", 3, IWL_CMD_LINK_CONFIG, Ours, IWL_LINK_CMD_SIZE);
}

static void TestMacAndPhy(void)
{
    REF_MAC_CONFIG RefMac;
    REF_PHY_CONTEXT RefPhy;
    unsigned char Ours[IWL_MAC_CMD_SIZE];

    /* the MAC context at the join (mac.c IwlVifJoin): the station's context not associated; the
     * reference's nic_not_ack_enabled is taken as the driver's 0, the capability not being in the set */
    OursMac(Ours, IWL_FW_CTXT_ACTION_MODIFY, 0, 0);
    RefMacFill(&RefMac, IWL_FW_CTXT_ACTION_MODIFY, 0, 0, 0);
    Compare("MAC_CONFIG MODIFY at the join", Ours, (const unsigned char *)&RefMac, IWL_MAC_CMD_SIZE,
            MacFields, sizeof(MacFields) / sizeof(MacFields[0]), None, 0);
    PrintPayload("ours, the MAC_CONFIG MODIFY at the join", 3, IWL_CMD_MAC_CONFIG, Ours, IWL_MAC_CMD_SIZE);
    printf("  (the reference's nic_not_ack_enabled at byte 32 is not known: the BZ HE capability is not in the reference set)\n");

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
}

int main(void)
{
    TestJoinLink();
    TestAfterLink();
    TestMacAndPhy();
    TestSessionProtect();
    printf("iwlbe join: 4 tests passed\n");
    return 0;
}
