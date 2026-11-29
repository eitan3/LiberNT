/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The transmit security: the privacy exemption list, the per-frame protection decision
 *              and the TX command's security fields, free of NDIS so the host test can pin them
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/*
 * Sources (LICENSING.md rule 7: interfaces and data formats dictated by function, re-declared
 * from the files named per block, definitions only):
 *   windot11.h:1190-1216     OID_DOT11_PRIVACY_EXEMPTION_LIST: struct DOT11_PRIVACY_EXEMPTION
 *                             (usEtherType in network byte order, usExemptionActionType
 *                             DOT11_EXEMPT_NO_EXEMPTION 0, DOT11_EXEMPT_ALWAYS 1,
 *                             DOT11_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE 2, usExemptionPacketType
 *                             DOT11_EXEMPT_UNICAST 1, MULTICAST 2, BOTH 3) and its list
 *   windot11.h:2067-2081     struct DOT11_EXTSTA_SEND_CONTEXT: usExemptionActionType, the
 *                             sender's action for the one frame, the same three values
 *   fw/api/tx.h:287-314      struct iwl_tx_cmd, TX_CMD_API_S_VER_10 to 12: len 0, flags 2,
 *                             offload_assist 4, dram_info 8, rate_n_flags 16, driver_timestamp 20,
 *                             reserved 24, 28 bytes; :73-90 enum iwl_tx_cmd_flags:
 *                             IWL_TX_FLAGS_CMD_RATE BIT(0), IWL_TX_FLAGS_ENCRYPT_DIS BIT(1), "frame
 *                             should not be encrypted, even if it belongs to a secured STA",
 *                             IWL_TX_FLAGS_HIGH_PRI BIT(2); :170-176 the offload positions
 *                             TX_CMD_OFFLD_MH_SIZE 8 and TX_CMD_OFFLD_PAD 13.  The security of
 *                             a frame is the flags word alone: the per-frame sec_ctl and key of
 *                             the older command (:219-244) are not in this one
 *   IEEE 802.11-2020 12.7, 12.5 (from memory, the standard is not in the reference set): the
 *                             EAPOL-Key frames of the 4-way and the group-key handshakes are
 *                             data frames sent unencrypted at the 802.11 level, the EAPOL-Key
 *                             protocol protecting itself (the MIC with the KCK, the key data
 *                             wrapped with the KEK); management frame protection protects
 *                             management frames alone
 */

#define DOT11_FC0_TYPE_MASK             0x0c
#define DOT11_FC0_TYPE_MGMT             0x00
#define DOT11_FC0_TYPE_CTRL             0x04
#define DOT11_FC0_TYPE_DATA             0x08
#define DOT11_FC1_PROTECTED             0x40

#define IWL_ETHERTYPE_EAPOL             0x888E
#define IWL_EXEMPT_NONE                 0
#define IWL_EXEMPT_ALWAYS               1
#define IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE 2
#define IWL_EXEMPT_PACKET_UNICAST       1
#define IWL_EXEMPT_PACKET_MULTICAST     2
#define IWL_EXEMPT_PACKET_BOTH          3
/* the entries the miniport keeps of OID_DOT11_PRIVACY_EXEMPTION_LIST (iwlcap.h's
 * uPrivacyExemptionListSize) */
#define IWL_PRIVACY_EXEMPTIONS          4

/* One entry of the privacy exemption list, in host byte order */
typedef struct _IWL_PRIVACY_EXEMPTION
{
    unsigned short EtherType;
    unsigned short Action;            /* IWL_EXEMPT_* */
    unsigned short PacketType;        /* IWL_EXEMPT_PACKET_* */
} IWL_PRIVACY_EXEMPTION, *PIWL_PRIVACY_EXEMPTION;

static inline
void
IwlSecPutLe16(
    unsigned char *Data,
    unsigned long Value)
{
    Data[0] = (unsigned char)Value;
    Data[1] = (unsigned char)(Value >> 8);
}

static inline
void
IwlSecPutLe32(
    unsigned char *Data,
    unsigned long Value)
{
    Data[0] = (unsigned char)Value;
    Data[1] = (unsigned char)(Value >> 8);
    Data[2] = (unsigned char)(Value >> 16);
    Data[3] = (unsigned char)(Value >> 24);
}

/* The EtherType of a data frame after its MAC header, an LLC/SNAP header of any OUI (the RFC 1042
 * and the bridge tunnel encapsulations nwifi builds, datapath.c:279-284), in host byte order;
 * 0 when the frame carries none */
static inline
unsigned short
IwlFrameEtherType(
    const unsigned char *Frame,
    unsigned long Length,
    unsigned long HeaderLength)
{
    if (HeaderLength > Length || Length - HeaderLength < 8 ||
        Frame[HeaderLength] != 0xAA || Frame[HeaderLength + 1] != 0xAA || Frame[HeaderLength + 2] != 0x03)
        return 0;
    return (unsigned short)((Frame[HeaderLength + 6] << 8) | Frame[HeaderLength + 7]);
}

/* The list's entry for an EtherType that covers the frame's kind (unicast or multicast); NULL when none */
static inline
const IWL_PRIVACY_EXEMPTION *
IwlExemptionFind(
    const IWL_PRIVACY_EXEMPTION *List,
    unsigned long Count,
    unsigned short EtherType,
    int Multicast)
{
    unsigned long i, Kind = Multicast ? IWL_EXEMPT_PACKET_MULTICAST : IWL_EXEMPT_PACKET_UNICAST;

    if (!EtherType)
        return NULL;
    for (i = 0; i < Count; i++)
        if (List[i].EtherType == EtherType &&
            (List[i].PacketType == IWL_EXEMPT_PACKET_BOTH || List[i].PacketType == Kind))
            return &List[i];
    return NULL;
}

typedef enum _IWL_TX_PROTECT
{
    IwlTxPlain = 0,
    IwlTxCcmp = 1
} IWL_TX_PROTECT;

/* What the driver knows when it sends a frame */
typedef struct _IWL_TX_SECURITY
{
    const IWL_PRIVACY_EXEMPTION *List;   /* the stored privacy exemption list, ListCount entries */
    unsigned long ListCount;
    int PairwiseKey;                     /* a pairwise key is installed and the driver protects with it */
    int Pmf;                             /* management frame protection is active on the link */
} IWL_TX_SECURITY, *PIWL_TX_SECURITY;

/* an action's exemption for this station: ALWAYS exempts, ON_KEY_MAPPING_KEY_UNAVAILABLE exempts
 * while no pairwise key exists, NO_EXEMPTION exempts nothing */
static inline
int
IwlExemptionApplies(
    unsigned short Action,
    int PairwiseKey)
{
    if (Action == IWL_EXEMPT_ALWAYS)
        return 1;
    return Action == IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE && !PairwiseKey;
}

/*
 * What the driver does to a frame before it goes out (rx.c IwlSendNetBuffer, mlme.c IwlSendManagement):
 * nothing, or CCMP in software with the pairwise key; the firmware encrypts nothing (the TX command
 * below).  A management frame is protected under management frame protection with the pairwise key,
 * a unicast one alone: a broadcast one would take the IGTK, and a station sends none.  A data frame
 * to a group address goes out plain, the driver has no group transmit key.  EAPOL goes out plain
 * whatever the sender or the list says: the EAPOL-Key frames of the handshakes are unencrypted at
 * the 802.11 level (the group-key handshake's included, after the pairwise key exists).  For every
 * other data frame the sender's action decides when it gave one (DOT11_EXTSTA_SEND_CONTEXT, the
 * ALWAYS of nwifi's EAPOL injects, datapath.c:552-553); with NO_EXEMPTION or no send context the
 * stored list decides for the frame's EtherType; a frame nobody exempts is protected when the
 * pairwise key exists.  HeaderLength is the MAC header's length, 0 for none known.
 */
static inline
IWL_TX_PROTECT
IwlTxProtection(
    const IWL_TX_SECURITY *S,
    const unsigned char *Frame,
    unsigned long Length,
    unsigned long HeaderLength,
    unsigned short SendAction)
{
    const IWL_PRIVACY_EXEMPTION *Exemption = NULL;
    unsigned short EtherType;
    int Multicast, Exempt = 0;

    if (Length < 24)
        return IwlTxPlain;
    Multicast = (Frame[4] & 0x01) != 0;

    if ((Frame[0] & DOT11_FC0_TYPE_MASK) != DOT11_FC0_TYPE_DATA)
        return (Frame[0] & DOT11_FC0_TYPE_MASK) == DOT11_FC0_TYPE_MGMT &&
               S->Pmf && S->PairwiseKey && !Multicast ? IwlTxCcmp : IwlTxPlain;

    if (Multicast)
        return IwlTxPlain;
    EtherType = IwlFrameEtherType(Frame, Length, HeaderLength);
    if (EtherType == IWL_ETHERTYPE_EAPOL)
        return IwlTxPlain;

    if (SendAction != IWL_EXEMPT_NONE)
        Exempt = IwlExemptionApplies(SendAction, S->PairwiseKey);
    else
    {
        Exemption = IwlExemptionFind(S->List, S->ListCount, EtherType, 0);
        Exempt = Exemption && IwlExemptionApplies(Exemption->Action, S->PairwiseKey);
    }
    return Exempt || !S->PairwiseKey ? IwlTxPlain : IwlTxCcmp;
}

/*
 * Build the TX command (IWL_TX_CMD_SIZE bytes, fw/api/tx.h:301-314): the frame's length with the
 * MAC header, the flags, the offload assist (the header's length in words at TX_CMD_OFFLD_MH_SIZE
 * and TX_CMD_OFFLD_PAD when it is odd), dram_info zero (the driver hands no PN), the rate and
 * flags word, and zero for the timestamp and the reserved word.  The flags are the caller's: the
 * driver sends IWL_TX_FLAGS_ENCRYPT_DIS with every frame, so the firmware encrypts nothing and a
 * frame the host protected in software goes out as it was built.  Size is the caller's buffer and
 * must be at least IWL_TX_CMD_SIZE.
 */
static inline
void
IwlTxCmdBuild(
    unsigned char *Cmd,
    unsigned long Size,
    unsigned short Length,
    unsigned long HeaderLength,
    unsigned long RateFlags,
    unsigned long TxFlags)
{
    unsigned long i;

    for (i = 0; i < Size; i++)
        Cmd[i] = 0;
    if (Size < IWL_TX_CMD_SIZE)
        return;

    IwlSecPutLe16(Cmd + 0, Length);
    IwlSecPutLe16(Cmd + 2, TxFlags);
    IwlSecPutLe32(Cmd + 4, ((HeaderLength / 2) << IWL_TX_OFFLOAD_MH_SHIFT) |
                        ((HeaderLength & 3) ? IWL_TX_OFFLOAD_PAD : 0));
    IwlSecPutLe32(Cmd + 16, RateFlags);
}
