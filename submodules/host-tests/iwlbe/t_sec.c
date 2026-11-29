/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The transmit security (iwlsec.h): the per-frame protection of a data frame, an EAPOL
 *              frame and a management frame before and after the pairwise key, under the sender's
 *              action and the stored privacy exemption list, and the TX command's security fields
 *              against the reference's struct iwl_tx_cmd (fw/api/tx.h:287-314)
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwlsec.h"

/* the reference's values (fw/api/tx.h): the command is 28 bytes from len to the reserved word and
 * carries no key field; the flags CMD_RATE BIT(0), ENCRYPT_DIS BIT(1), HIGH_PRI BIT(2) (:81-85); the
 * offload positions MH_SIZE 8 and PAD 13 (:170-176); the OID's actions and packet types
 * (windot11.h:1195-1203) and the EAPOL EtherType */
C_ASSERT(IWL_TX_CMD_SIZE == 28 && IWL_TX_FLAGS_CMD_RATE == 0x01 && IWL_TX_FLAGS_ENCRYPT_DIS == 0x02 && IWL_TX_FLAGS_HIGH_PRI == 0x04);
C_ASSERT(IWL_TX_OFFLOAD_MH_SHIFT == 8 && IWL_TX_OFFLOAD_PAD == 0x2000);
C_ASSERT(IWL_EXEMPT_NONE == 0 && IWL_EXEMPT_ALWAYS == 1 && IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE == 2);
C_ASSERT(IWL_EXEMPT_PACKET_UNICAST == 1 && IWL_EXEMPT_PACKET_MULTICAST == 2 && IWL_EXEMPT_PACKET_BOTH == 3);
C_ASSERT(IWL_ETHERTYPE_EAPOL == 0x888E && IWL_PRIVACY_EXEMPTIONS == 4);
C_ASSERT(DOT11_FC0_TYPE_DATA == 0x08 && DOT11_FC0_TYPE_MGMT == 0x00 && DOT11_FC0_TYPE_CTRL == 0x04 && DOT11_FC1_PROTECTED == 0x40);

static const unsigned char Station[6] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15 };
static const unsigned char Ap[6] = { 0x20, 0x21, 0x22, 0x23, 0x24, 0x25 };
static const unsigned char Broadcast[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
static const unsigned char SnapIp[8] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00, 0x08, 0x00 };
static const unsigned char SnapEapol[8] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00, 0x88, 0x8E };
static const unsigned char SnapEapolTunnel[8] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0xF8, 0x88, 0x8E };
static const unsigned char Payload[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };

/* the TX command mac.c IwlTxFrame asks for with every frame: the command's rate and no firmware
 * encryption, the host protecting in software; a protected frame's TX command is the same as a
 * plain one's (the protection is in the frame's bytes) */
#define TX_FLAGS_EVERY_FRAME (IWL_TX_FLAGS_CMD_RATE | IWL_TX_FLAGS_ENCRYPT_DIS)

static unsigned long Le32(const unsigned char *Data)
{
    return (unsigned long)Data[0] | ((unsigned long)Data[1] << 8) | ((unsigned long)Data[2] << 16) |
           ((unsigned long)Data[3] << 24);
}

/* a ToDS data frame the station sends: A1 the AP (or the broadcast), A2 the station, A3 the
 * destination; QoS adds the two control bytes; the LLC/SNAP header and a payload follow */
static unsigned long BuildData(unsigned char *F, int Qos, int Group, const unsigned char *Snap)
{
    unsigned long Length = 24;

    memset(F, 0, 128);
    F[0] = DOT11_FC0_TYPE_DATA;
    F[1] = 0x01;
    memcpy(F + 4, Group ? Broadcast : Ap, 6);
    memcpy(F + 10, Station, 6);
    memcpy(F + 16, Ap, 6);
    if (Qos)
    {
        F[0] |= 0x80;
        F[24] = 0;
        F[25] = 0;
        Length = 26;
    }
    memcpy(F + Length, Snap, 8);
    memcpy(F + Length + 8, Payload, sizeof(Payload));
    return Length + 8 + sizeof(Payload);
}

/* a management frame to the AP (deauthentication), or to the broadcast */
static unsigned long BuildManagement(unsigned char *F, int Group)
{
    memset(F, 0, 128);
    F[0] = DOT11_FC0_TYPE_MGMT | 0xC0;
    F[1] = 0;
    memcpy(F + 4, Group ? Broadcast : Ap, 6);
    memcpy(F + 10, Station, 6);
    memcpy(F + 16, Ap, 6);
    F[24] = 3;
    return 26;
}

static IWL_TX_SECURITY Security(const IWL_PRIVACY_EXEMPTION *List, unsigned long Count, int Key, int Pmf)
{
    IWL_TX_SECURITY S;

    memset(&S, 0, sizeof(S));
    S.List = List;
    S.ListCount = Count;
    S.PairwiseKey = Key;
    S.Pmf = Pmf;
    return S;
}

/* the TX command of a frame: the layout of fw/api/tx.h:301-314 */
static void TestTxCmd(void)
{
    unsigned char Cmd[IWL_TX_CMD_SIZE];
    unsigned long i;

    /* a 100-byte frame with a 24-byte header: len 100, the flags the driver sends with every
     * frame, the header in words (12) at MH_SIZE, no pad, dram_info zero (no PN handed), the rate
     * and flags word at 16, the timestamp and the reserved word zero */
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlTxCmdBuild(Cmd, sizeof(Cmd), 100, 24, 0x00008D02, TX_FLAGS_EVERY_FRAME);
    assert(Cmd[0] == 100 && Cmd[1] == 0);
    assert(Cmd[2] == 0x03 && Cmd[3] == 0x00);
    assert(Le32(Cmd + 4) == (12UL << 8));
    for (i = 8; i < 16; i++)
        assert(Cmd[i] == 0);
    assert(Le32(Cmd + 16) == 0x00008D02);
    for (i = 20; i < IWL_TX_CMD_SIZE; i++)
        assert(Cmd[i] == 0);

    /* a 26-byte header: 13 words and the pad bit */
    IwlTxCmdBuild(Cmd, sizeof(Cmd), 60, 26, 0x00008D02, TX_FLAGS_EVERY_FRAME);
    assert(Le32(Cmd + 4) == ((13UL << 8) | IWL_TX_OFFLOAD_PAD) && Cmd[0] == 60);

    /* the security of the command is its flags word alone: no byte of the command names a key */
    IwlTxCmdBuild(Cmd, sizeof(Cmd), 100, 24, 0x00008D02, IWL_TX_FLAGS_CMD_RATE | IWL_TX_FLAGS_HIGH_PRI);
    assert(Cmd[2] == 0x05 && Le32(Cmd + 8) == 0 && Le32(Cmd + 12) == 0);

    /* a buffer too short for the command is zeroed over its length and nothing else is written */
    memset(Cmd, 0xA5, sizeof(Cmd));
    IwlTxCmdBuild(Cmd, IWL_TX_CMD_SIZE - 1, 100, 24, 0x00008D02, TX_FLAGS_EVERY_FRAME);
    for (i = 0; i < IWL_TX_CMD_SIZE - 1; i++)
        assert(Cmd[i] == 0);
    assert(Cmd[IWL_TX_CMD_SIZE - 1] == 0xA5);
    printf("tx cmd: len, flags 0x%02x with every frame, offload 12 words / 13 words and the pad, no PN, no key field\n",
           (unsigned)TX_FLAGS_EVERY_FRAME);
}

static void TestBeforeKeys(void)
{
    unsigned char F[128];
    unsigned long EapolLength = BuildData(F, 0, 0, SnapEapol);
    unsigned long Length = BuildData(F, 0, 0, SnapIp);
    unsigned long MgmtLength;
    IWL_TX_SECURITY S = Security(NULL, 0, 0, 0);

    /* before the pairwise key: nothing is protected, whatever the sender says */
    assert(IwlTxProtection(&S, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    assert(IwlTxProtection(&S, F, Length, 24, IWL_EXEMPT_ALWAYS) == IwlTxPlain);
    assert(IwlTxProtection(&S, F, EapolLength, 24, IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE) == IwlTxPlain);
    MgmtLength = BuildManagement(F, 0);
    assert(IwlTxProtection(&S, F, MgmtLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);

    /* a list entry that exempts while no key exists exempts; one that exempts nothing leaves the
     * frame plain for want of a key */
    {
        const IWL_PRIVACY_EXEMPTION List[2] = { { 0x0800, IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE, IWL_EXEMPT_PACKET_BOTH },
                                                { 0x0806, IWL_EXEMPT_NONE, IWL_EXEMPT_PACKET_BOTH } };
        IWL_TX_SECURITY L = Security(List, 2, 0, 0);
        unsigned long ArpLength = BuildData(F, 0, 0, SnapIp);

        F[30] = 0x08; F[31] = 0x06;
        assert(IwlTxProtection(&L, F, ArpLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
        F[30] = 0x08; F[31] = 0x00;
        assert(IwlTxProtection(&L, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    }
    printf("before keys: data, EAPOL and management frames plain whatever the sender or the list says\n");
}

static void TestAfterKeys(void)
{
    unsigned char F[128];
    unsigned long EapolLength = BuildData(F, 0, 0, SnapEapol);
    unsigned long Length = BuildData(F, 0, 0, SnapIp);
    unsigned long MgmtLength;
    IWL_TX_SECURITY S = Security(NULL, 0, 1, 1);
    IWL_PRIVACY_EXEMPTION List[4];

    /* a data frame after the pairwise key: protected in software, the sender saying nothing */
    assert(IwlTxProtection(&S, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxCcmp);

    /* EAPOL after the pairwise key goes out plain at the 802.11 level: the group-key handshake's
     * messages follow the pairwise key (802.11 12.7, from memory), so whatever the sender says and
     * whatever the list says; the old rule protected every unicast data frame once the key existed */
    BuildData(F, 0, 0, SnapEapol);
    assert(IwlTxProtection(&S, F, EapolLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    assert(IwlTxProtection(&S, F, EapolLength, 24, IWL_EXEMPT_ALWAYS) == IwlTxPlain);
    assert(IwlTxProtection(&S, F, EapolLength, 24, IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE) == IwlTxPlain);
    memset(List, 0, sizeof(List));
    List[0].EtherType = IWL_ETHERTYPE_EAPOL;
    List[0].Action = IWL_EXEMPT_NONE;
    List[0].PacketType = IWL_EXEMPT_PACKET_BOTH;
    {
        IWL_TX_SECURITY E = Security(List, 1, 1, 1);

        assert(IwlTxProtection(&E, F, EapolLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    }
    /* the QoS form of the same frame, the LLC/SNAP header after the two control bytes */
    EapolLength = BuildData(F, 1, 0, SnapEapol);
    assert(IwlTxProtection(&S, F, EapolLength, 26, IWL_EXEMPT_NONE) == IwlTxPlain);
    /* and the bridge tunnel encapsulation */
    EapolLength = BuildData(F, 0, 0, SnapEapolTunnel);
    assert(IwlTxProtection(&S, F, EapolLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);

    /* the sender's action for the other data frames: ALWAYS plain; ON_KEY_MAPPING_KEY_UNAVAILABLE
     * exempts nothing once the key exists */
    BuildData(F, 0, 0, SnapIp);
    assert(IwlTxProtection(&S, F, Length, 24, IWL_EXEMPT_ALWAYS) == IwlTxPlain);
    assert(IwlTxProtection(&S, F, Length, 24, IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE) == IwlTxCcmp);

    /* the stored list decides for a frame the sender did not mark */
    memset(List, 0, sizeof(List));
    List[0].EtherType = 0x0800;
    List[0].Action = IWL_EXEMPT_ALWAYS;
    List[0].PacketType = IWL_EXEMPT_PACKET_BOTH;
    {
        IWL_TX_SECURITY L = Security(List, 1, 1, 1);

        assert(IwlTxProtection(&L, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
        assert(IwlTxProtection(&L, F, Length, 24, IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE) == IwlTxCcmp);
    }
    List[0].Action = IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE;
    List[0].PacketType = IWL_EXEMPT_PACKET_UNICAST;
    {
        IWL_TX_SECURITY L = Security(List, 1, 1, 1), NoKey = Security(List, 1, 0, 0);

        assert(IwlTxProtection(&L, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxCcmp);
        assert(IwlTxProtection(&NoKey, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    }
    /* an entry for multicast frames alone does not reach a unicast one */
    List[0].Action = IWL_EXEMPT_ALWAYS;
    List[0].PacketType = IWL_EXEMPT_PACKET_MULTICAST;
    {
        IWL_TX_SECURITY L = Security(List, 1, 1, 1);

        assert(IwlTxProtection(&L, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxCcmp);
    }
    /* an EtherType of 0 is no EtherType: never matched, never parsed */
    List[0].EtherType = 0;
    List[0].PacketType = IWL_EXEMPT_PACKET_BOTH;
    {
        IWL_TX_SECURITY L = Security(List, 1, 1, 1);

        assert(IwlTxProtection(&L, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxCcmp);
    }

    /* a frame to a group address: plain, the driver has no group transmit key */
    Length = BuildData(F, 0, 1, SnapIp);
    assert(IwlTxProtection(&S, F, Length, 24, IWL_EXEMPT_NONE) == IwlTxPlain);

    /* a management frame after the association with protection: a unicast one gets CCMP with the
     * pairwise key in software (802.11w, the robust frames), a broadcast one nothing (it would take
     * the IGTK, which a station never sends), and none without the protection active */
    MgmtLength = BuildManagement(F, 0);
    assert(IwlTxProtection(&S, F, MgmtLength, 24, IWL_EXEMPT_NONE) == IwlTxCcmp);
    MgmtLength = BuildManagement(F, 1);
    assert(IwlTxProtection(&S, F, MgmtLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    {
        IWL_TX_SECURITY NoPmf = Security(NULL, 0, 1, 0);

        MgmtLength = BuildManagement(F, 0);
        assert(IwlTxProtection(&NoPmf, F, MgmtLength, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    }

    /* a control frame and a frame too short to read: plain */
    F[0] = DOT11_FC0_TYPE_CTRL | 0xB0;
    assert(IwlTxProtection(&S, F, 30, 24, IWL_EXEMPT_NONE) == IwlTxPlain);
    assert(IwlTxProtection(&S, F, 10, 0, IWL_EXEMPT_NONE) == IwlTxPlain);
    printf("after keys: data CCMP, EAPOL plain in every form, ALWAYS plain, the list honoured, "
           "management CCMP under protection, group plain\n");
}

static void TestEtherTypeAndList(void)
{
    unsigned char F[128];
    unsigned long Length = BuildData(F, 0, 0, SnapIp);
    IWL_PRIVACY_EXEMPTION List[3] = { { 0x0800, IWL_EXEMPT_ALWAYS, IWL_EXEMPT_PACKET_UNICAST },
                                      { 0x888E, IWL_EXEMPT_ON_KEY_MAPPING_KEY_UNAVAILABLE, IWL_EXEMPT_PACKET_BOTH },
                                      { 0x0800, IWL_EXEMPT_ALWAYS, IWL_EXEMPT_PACKET_MULTICAST } };

    assert(IwlFrameEtherType(F, Length, 24) == 0x0800);
    /* two bytes past the header start is inside the SNAP header: no type */
    assert(IwlFrameEtherType(F, Length, 26) == 0);
    /* the two control bytes of a QoS frame shift the header: the EtherType read at 24 is the
     * QoS control and the first SNAP byte, not a type */
    Length = BuildData(F, 1, 0, SnapEapol);
    assert(IwlFrameEtherType(F, Length, 26) == 0x888E && IwlFrameEtherType(F, Length, 24) == 0);
    /* no SNAP header, a header past the frame, a frame that ends with the header */
    F[26] = 0xFF;
    assert(IwlFrameEtherType(F, Length, 26) == 0);
    assert(IwlFrameEtherType(F, Length, 60) == 0);
    assert(IwlFrameEtherType(F, 26, 24) == 0);
    assert(IwlFrameEtherType(F, 31, 24) == 0);

    /* the list: by EtherType and by the frame's kind, the first entry of a kind winning, none for 0 */
    assert(IwlExemptionFind(List, 3, 0x0800, 0) == &List[0]);
    assert(IwlExemptionFind(List, 3, 0x0800, 1) == &List[2]);
    assert(IwlExemptionFind(List, 3, 0x888E, 0) == &List[1] && IwlExemptionFind(List, 3, 0x888E, 1) == &List[1]);
    assert(IwlExemptionFind(List, 3, 0x0806, 0) == NULL);
    assert(IwlExemptionFind(List, 3, 0, 0) == NULL && IwlExemptionFind(NULL, 0, 0x0800, 0) == NULL);
    printf("ether type: the SNAP header of a QoS or plain data frame, any OUI; the list by type and kind\n");
}

int main(void)
{
    TestTxCmd();
    TestBeforeKeys();
    TestAfterKeys();
    TestEtherTypeAndList();
    printf("iwlbe sec: 4 tests passed\n");
    return 0;
}
