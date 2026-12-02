/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Firmware MAC, link, PHY and station contexts, scanning and frame transmit
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#include "iwlbe.h"
#include "iwlctx.h"
#include "iwlflush.h"

#define NDEBUG
#include <debug.h>

#define IWL_TX_RETRY_MS                 20

static const UCHAR IwlProbeRates2G[] = { DOT11_IE_RATES, 8, 0x82, 0x84, 0x8b, 0x96, 0x0c, 0x12, 0x18, 0x24,
                                         DOT11_IE_EXT_RATES, 4, 0x30, 0x48, 0x60, 0x6c };
static const UCHAR IwlProbeRates5G[] = { DOT11_IE_RATES, 8, 0x8c, 0x12, 0x98, 0x24, 0xb0, 0x48, 0x60, 0x6c };
static const UCHAR IwlTpcReport[] = { DOT11_IE_VENDOR, 7, 0x00, 0x50, 0xf2, 0x08, 0x00, 0x00, 0x00 };

static
UCHAR
IwlBandOf(
    _In_ ULONG Channel)
{
    return Channel > 14 ? IWL_PHY_BAND_5 : IWL_PHY_BAND_24;
}

static
NTSTATUS
IwlSendPhyContext(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Action,
    _In_ UCHAR Channel)
{
    UCHAR Cmd[IWL_PHY_CMD_SIZE];
    IWL_PHY_PARAMS Params;

    Params.Action = Action;
    Params.IdAndColor = IWL_PHY_ID;
    Params.Channel = Channel;
    IwlPhyContextBuild(Cmd, sizeof(Cmd), &Params);
    return IwlSendCommand(Adapter, IWL_GRP_LEGACY, IWL_CMD_PHY_CONTEXT, Cmd, sizeof(Cmd), NULL, 0, NULL);
}

static
NTSTATUS
IwlSendMac(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Action)
{
    UCHAR Cmd[IWL_MAC_CMD_SIZE];
    IWL_MAC_PARAMS Params;

    Params.Action = Action;
    Params.IdAndColor = IWL_MAC_ID;
    Params.Address = Adapter->CurrentAddress;
    Params.Associated = Adapter->Aid != 0;
    Params.Aid = (unsigned short)Adapter->Aid;
    IwlMacConfigBuild(Cmd, sizeof(Cmd), &Params);
    return IwlSendCommand(Adapter, IWL_GRP_MAC_CONF, IWL_CMD_MAC_CONFIG, Cmd, sizeof(Cmd), NULL, 0, NULL);
}

static
NTSTATUS
IwlSendLink(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Action,
    _In_ ULONG PhyId,
    _In_ ULONG ModifyMask,
    _In_ BOOLEAN Active,
    _In_ USHORT BeaconInterval,
    _In_ UCHAR DtimPeriod)
{
    UCHAR Cmd[IWL_LINK_CMD_SIZE];
    IWL_LINK_PARAMS Params;

    RtlZeroMemory(&Params, sizeof(Params));
    Params.Action = Action;
    Params.LinkId = IWL_LINK_FW_ID;
    Params.MacId = IWL_MAC_ID;
    Params.PhyId = PhyId;
    Params.Address = Adapter->CurrentAddress;
    Params.ModifyMask = ModifyMask;
    Params.Active = Active ? 1 : 0;
    Params.Channel = Adapter->CurrentChannel;
    Params.BeaconInterval = BeaconInterval;
    Params.DtimPeriod = DtimPeriod;
    /* the BSS's basic rates, preamble mode, slot time and HT from its beacon, as the join took them
     * (IwlVifJoin); the mandatory set before any join */
    Params.CckRates = Adapter->LinkRates.CckRates;
    Params.OfdmRates = Adapter->LinkRates.OfdmRates;
    Params.ShortPreamble = Adapter->LinkRates.ShortPreamble;
    Params.ShortSlot = Adapter->LinkRates.ShortSlot;
    Params.Ht = Adapter->LinkRates.Ht;
    IwlLinkConfigBuild(Cmd, sizeof(Cmd), &Params);
    return IwlSendCommand(Adapter, IWL_GRP_MAC_CONF, IWL_CMD_LINK_CONFIG, Cmd, sizeof(Cmd), NULL, 0, NULL);
}

static
NTSTATUS
IwlSendStation(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Cmd[IWL_STA_CMD_SIZE];

    RtlZeroMemory(Cmd, sizeof(Cmd));
    IwlPutLe32(Cmd + IWL_STA_ID, IWL_STA_ID_AP);
    IwlPutLe32(Cmd + IWL_STA_LINK_MASK, IWL_BIT(IWL_LINK_FW_ID));
    RtlCopyMemory(Cmd + IWL_STA_PEER_MLD, Adapter->Bssid, IWL_ADDRESS_LENGTH);
    RtlCopyMemory(Cmd + IWL_STA_PEER_LINK, Adapter->Bssid, IWL_ADDRESS_LENGTH);
    IwlPutLe32(Cmd + IWL_STA_TYPE, IWL_STA_TYPE_PEER);
    IwlPutLe32(Cmd + IWL_STA_ASSOC_ID, Adapter->Aid);
    IwlPutLe32(Cmd + IWL_STA_MFP, (!Adapter->Aid || Adapter->PmfActive) ? 1 : 0);
    return IwlSendCommand(Adapter, IWL_GRP_MAC_CONF, IWL_CMD_STA_CONFIG, Cmd, sizeof(Cmd), NULL, 0, NULL);
}

static
VOID
IwlProtectSession(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Cmd[IWL_SESSION_CMD_SIZE];

    IwlSessionProtectBuild(Cmd, sizeof(Cmd), IWL_LINK_FW_ID, IWL_SESSION_DURATION_TU);
    Adapter->SessionProtected = NT_SUCCESS(IwlSendCommand(Adapter, IWL_GRP_MAC_CONF, IWL_CMD_SESSION_PROTECTION,
                                                           Cmd, sizeof(Cmd), NULL, 0, NULL));
}

/* The link's session protection ended, once per protection that started (iwlctx.h
 * IwlSessionProtectEnd): after the association's commands, where the reference ends it when a beacon
 * of the associated AP arrives (mvm/mac80211.c:2673-2679), and at the link's deactivation, where the
 * reference ends it before the link command (mvm/link.c:112-118) */
static
VOID
IwlEndSession(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Cmd[IWL_SESSION_CMD_SIZE];

    if (!Adapter->SessionProtected)
        return;
    Adapter->SessionProtected = FALSE;
    IwlSessionProtectEnd(Cmd, sizeof(Cmd), IWL_LINK_FW_ID);
    IwlSendCommand(Adapter, IWL_GRP_MAC_CONF, IWL_CMD_SESSION_PROTECTION, Cmd, sizeof(Cmd), NULL, 0, NULL);
}

NTSTATUS
IwlVifInit(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;

    Adapter->CurrentChannel = 1;
    Adapter->Aid = 0;
    Adapter->BeaconInterval = 0;
    RtlZeroMemory(&Adapter->LinkRates, sizeof(Adapter->LinkRates));
    Adapter->StationAdded = FALSE;
    Adapter->LinkActive = FALSE;

    Status = IwlSendPhyContext(Adapter, IWL_FW_CTXT_ACTION_ADD, Adapter->CurrentChannel);
    if (!NT_SUCCESS(Status))
        return Status;
    Adapter->PhyAdded = TRUE;

    Status = IwlSendMac(Adapter, IWL_FW_CTXT_ACTION_ADD);
    if (!NT_SUCCESS(Status))
        return Status;
    Adapter->MacAdded = TRUE;

    Status = IwlSendLink(Adapter, IWL_FW_CTXT_ACTION_ADD, IWL_FW_CTXT_INVALID, 0, FALSE, 0, 0);
    if (!NT_SUCCESS(Status))
        return Status;

    DPRINT1("IWLBE: station interface ready\n");
    return STATUS_SUCCESS;
}

VOID
IwlSetRxFilter(
    _In_ PIWL_ADAPTER Adapter,
    _In_ BOOLEAN AllBeacons)
{
    /* Beacons stay enabled after association: the link watchdog in mlme.c counts them. */
    Adapter->AllBeacons = AllBeacons;
}

/* The station's queues flushed and drained before the firmware removes them, the reference's order
 * for a station that goes (mvm/mld-sta.c:795-829 iwl_mvm_mld_rm_sta: iwl_mvm_flush_sta_tids for
 * every TID, iwl_mvm_wait_sta_queues_empty, and only then the SCD_QUEUE_CONFIG of each queue and
 * STA_REMOVE): the driver released the queues as they stood, and the firmware asserted on the
 * STA_REMOVE of a station whose data queue could still hold the download's acknowledgments and
 * whose management queue held the deauthentication frame the leave had queued 20 ms before (the
 * log of WIFI-20: umac ADVANCED_SYSASSERT with 03:0c as its last command, lmac
 * NMI_INTERRUPT_UMAC_FATAL).  TXPATH_FLUSH for the station and every TID (mvm/tx.c:2233-2256; the
 * command and the response in iwlflush.h): the response lists every queue the firmware dumped with
 * its read pointer after the dump, which the driver takes as its own through IwlReclaimTx
 * (mvm/tx.c:2289-2305 iwl_mvm_tx_reclaim).  A reply without the list, or none at all, leaves the
 * queues to their transmit responses: each waited for until it is empty or IWL_FLUSH_WAIT_MS
 * passed (pcie/trans.c:2608-2668 iwl_trans_pcie_wait_txq_empty, the driver's own read and write
 * pointers as that wait reads them).  A frame the flush dumped is a frame the firmware did not
 * transmit: the deauthentication went out before it, or is lost with the link */
static
VOID
IwlFlushStation(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Cmd[IWL_FLUSH_CMD_SIZE], Resp[IWL_FLUSH_RSP_SIZE];
    PIWL_TXQ Queues[2] = { &Adapter->DataQueue, &Adapter->MgmtQueue };
    USHORT Tid, Queue, Before, After, DataRead, DataWrite, MgmtRead, MgmtWrite;
    ULONG Returned = 0, Count, i, Waited;
    BOOLEAN Busy;
    NTSTATUS Status;

    IwlFlushCmdBuild(Cmd, sizeof(Cmd), IWL_STA_ID_AP, 0xffff);
    Status = IwlSendCommand(Adapter, IWL_GRP_LONG, IWL_CMD_TXPATH_FLUSH, Cmd, sizeof(Cmd),
                            Resp, sizeof(Resp), &Returned);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: flush of station %u failed 0x%08lx: the queues drain by their responses alone\n",
                (ULONG)IWL_STA_ID_AP, Status);
        Returned = 0;
    }

    Count = IwlFlushRspCount(Resp, Returned, IWL_STA_ID_AP);
    DPRINT1("IWLBE: flush station %u: %lu queues dumped\n", (ULONG)IWL_STA_ID_AP, Count);
    for (i = 0; i < Count; i++)
    {
        if (!IwlFlushRspQueue(Resp, Returned, i, &Tid, &Queue, &Before, &After))
            break;
        DPRINT1("IWLBE: flush: queue %u tid %u read %u -> %u\n",
                (ULONG)Queue, (ULONG)Tid, (ULONG)Before, (ULONG)After);
        IwlReclaimTx(Adapter, Queue, After);
    }

    for (Waited = 0; Waited < IWL_FLUSH_WAIT_MS; Waited++)
    {
        NdisAcquireSpinLock(&Adapter->TxLock);
        Busy = FALSE;
        for (i = 0; i < RTL_NUMBER_OF(Queues); i++)
        {
            if (Queues[i]->Ready && Queues[i]->Read != Queues[i]->Write)
                Busy = TRUE;
        }
        NdisReleaseSpinLock(&Adapter->TxLock);
        if (!Busy)
            break;
        IwlSleep(1);
    }

    NdisAcquireSpinLock(&Adapter->TxLock);
    Busy = (Queues[0]->Ready && Queues[0]->Read != Queues[0]->Write) ||
           (Queues[1]->Ready && Queues[1]->Read != Queues[1]->Write);
    DataRead = Queues[0]->Read;
    DataWrite = Queues[0]->Write;
    MgmtRead = Queues[1]->Read;
    MgmtWrite = Queues[1]->Write;
    NdisReleaseSpinLock(&Adapter->TxLock);
    DPRINT1("IWLBE: flush: the station's queues %s after %lu ms (data read %u write %u, mgmt read %u write %u)\n",
            Busy ? "still busy" : "empty", Waited, (ULONG)DataRead, (ULONG)DataWrite,
            (ULONG)MgmtRead, (ULONG)MgmtWrite);
}

static
VOID
IwlTearDownStation(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Cmd[4];

    if (Adapter->StationAdded)
    {
        IwlFlushStation(Adapter);
        IwlReleaseTxQueue(Adapter, &Adapter->DataQueue, 0, TRUE);
        IwlReleaseTxQueue(Adapter, &Adapter->MgmtQueue, IWL_MGMT_TID, TRUE);
        IwlPutLe32(Cmd, IWL_STA_ID_AP);
        IwlSendCommand(Adapter, IWL_GRP_MAC_CONF, IWL_CMD_STA_REMOVE, Cmd, sizeof(Cmd), NULL, 0, NULL);
        Adapter->StationAdded = FALSE;
    }

    if (Adapter->LinkActive)
    {
        IwlEndSession(Adapter);
        IwlSendLink(Adapter, IWL_FW_CTXT_ACTION_MODIFY, IWL_PHY_ID, IWL_LINK_MODIFY_ACTIVE, FALSE,
                    Adapter->BeaconInterval, 1);
        Adapter->LinkActive = FALSE;
    }
}

/* The link taken down in the reference's order for a disassociation: the MAC context not associated
 * first, as the reference changes it at BSS_CHANGED_ASSOC before mac80211 removes the station
 * (mvm/mld-mac80211.c:609-611 iwl_mvm_mld_mac_ctxt_changed, then the station's state change through
 * mvm/mac80211.c:4060-4066), so the station never goes while the MAC context still claims the
 * association with it; then the station, flushed and drained (IwlFlushStation) and removed with its
 * queues, the link inactive (mvm/link.c:272-279 iwl_mvm_disable_link deactivates before it removes;
 * the driver keeps its link, inactive) */
VOID
IwlVifClearLink(
    _In_ PIWL_ADAPTER Adapter)
{
    if (Adapter->Aid)
    {
        Adapter->Aid = 0;
        IwlSendMac(Adapter, IWL_FW_CTXT_ACTION_MODIFY);
    }
    IwlTearDownStation(Adapter);
    RtlZeroMemory(Adapter->Bssid, IWL_ADDRESS_LENGTH);
}

/* The contexts of a join before the authentication, in the reference's order for a station: the MAC
 * context at the BSSID change (mvm/mac80211.c:2755 iwl_mvm_mac_ctxt_changed: the same station
 * context, not associated, beacons accepted), the PHY context on the BSS's channel at the channel
 * context's assignment (:4898 iwl_mvm_phy_ctxt_add, :4971 iwl_mvm_phy_ctxt_changed), then the link
 * in two steps as the channel context's assignment does it (mvm/mld-mac80211.c:210-228
 * iwl_mvm_mld_assign_vif_chanctx): first a MODIFY with an empty mask and the active flag clear, "send
 * it first with phy context ID" - the link was added with an invalid context id and takes the real
 * one only until it is active (mvm/link.c:120-127) - then the activation with LINK_CONTEXT_MODIFY_ACTIVE
 * and LINK_CONTEXT_MODIFY_RATES_INFO, the active flag set.  The protection, the QoS parameters and
 * the beacon timing follow the association, as the reference sends them at the ASSOC state
 * (mvm/mac80211.c:3845: everything but the active flag; LINK_CONTEXT_MODIFY_BEACON_TIMING "can be set
 * only once after assoc", fw/api/mac-cfg.h:493-496).
 * Then the station, its queues and the session protection as before, the protection last as the
 * reference's mgd_prepare_tx sends it before the authentication frame (mvm/mac80211.c:4140-4152) */
NTSTATUS
IwlVifJoin(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Channel,
    _In_reads_bytes_(IWL_ADDRESS_LENGTH) const UCHAR *Bssid,
    _In_ USHORT BeaconInterval,
    _In_ UCHAR DtimPeriod,
    _In_ const IWL_BSS_RATES *Rates)
{
    NTSTATUS Status;

    if (!Adapter->MacAdded || !Adapter->PhyAdded || Adapter->FirmwareDead)
        return STATUS_DEVICE_NOT_READY;

    Status = IwlSendMac(Adapter, IWL_FW_CTXT_ACTION_MODIFY);
    if (!NT_SUCCESS(Status))
        return Status;

    Status = IwlSendPhyContext(Adapter, IWL_FW_CTXT_ACTION_MODIFY, Channel);
    if (!NT_SUCCESS(Status))
        return Status;
    Adapter->CurrentChannel = Channel;

    /* the link's rates, preamble mode, slot time and HT are the BSS's from here on: IwlBssRates made
     * them of its beacon before the join (mlme.c IwlDoConnect) */
    Adapter->LinkRates = *Rates;

    /* the link takes the channel context's id only while it is inactive: bind it now, mask empty */
    Status = IwlSendLink(Adapter, IWL_FW_CTXT_ACTION_MODIFY, IWL_PHY_ID, 0, FALSE, 0, 0);
    if (!NT_SUCCESS(Status))
        return Status;

    IwlTearDownStation(Adapter);
    RtlCopyMemory(Adapter->Bssid, Bssid, IWL_ADDRESS_LENGTH);
    Adapter->Aid = 0;
    Adapter->BeaconInterval = BeaconInterval;

    Status = IwlSendLink(Adapter, IWL_FW_CTXT_ACTION_MODIFY, IWL_PHY_ID,
                         IWL_LINK_MODIFY_ACTIVE | IWL_LINK_MODIFY_RATES, TRUE, BeaconInterval, DtimPeriod);
    if (!NT_SUCCESS(Status))
        return Status;
    Adapter->LinkActive = TRUE;

    Status = IwlSendStation(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;
    Adapter->StationAdded = TRUE;

    Status = IwlAllocateTxQueue(Adapter, &Adapter->MgmtQueue, IWL_MGMT_TID);
    if (NT_SUCCESS(Status))
        Status = IwlAllocateTxQueue(Adapter, &Adapter->DataQueue, 0);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: transmit queue setup failed 0x%08lx\n", Status);
        return Status;
    }

    IwlProtectSession(Adapter);
    return STATUS_SUCCESS;
}

/* After the association: the station with its AID, the MAC context associated (mvm/mac80211.c:3884
 * at the authorized state) and the link with everything but the active flag as the reference sends it
 * at the ASSOC state (mvm/mac80211.c:3845-3848: LINK_CONTEXT_MODIFY_ALL & ~LINK_CONTEXT_MODIFY_ACTIVE,
 * the HE parameters dropped for a link without HE, mvm/link.c:157-161, and the EHT parameters for a
 * PHY context command of version 6, :191-207: the rates, the protection, the QoS parameters, the
 * beacon timing and the BSS color disable bit, 0x5e); the active flag is written though the mask does
 * not cover it, as the reference writes it (link.c:132); the rates, the preamble, the slot time and
 * the HT flag are the BSS's, as the join took them from its beacon */
NTSTATUS
IwlVifAssociated(
    _In_ PIWL_ADAPTER Adapter,
    _In_ USHORT Aid,
    _In_ USHORT BeaconInterval,
    _In_ UCHAR DtimPeriod,
    _In_ const IWL_BSS_RATES *Rates)
{
    NTSTATUS Status;

    Adapter->Aid = Aid ? Aid : 1;
    Adapter->BeaconInterval = BeaconInterval;
    Adapter->LinkRates = *Rates;
    Status = IwlSendStation(Adapter);
    if (NT_SUCCESS(Status))
        Status = IwlSendMac(Adapter, IWL_FW_CTXT_ACTION_MODIFY);
    if (NT_SUCCESS(Status))
        Status = IwlSendLink(Adapter, IWL_FW_CTXT_ACTION_MODIFY, IWL_PHY_ID,
                             IWL_LINK_MODIFY_RATES | IWL_LINK_MODIFY_PROTECT | IWL_LINK_MODIFY_QOS |
                             IWL_LINK_MODIFY_BEACON | IWL_LINK_MODIFY_BSS_COLOR_DIS,
                             TRUE, BeaconInterval, DtimPeriod);
    /* the protection that carried the authentication and the association is over */
    IwlEndSession(Adapter);
    return Status;
}

NTSTATUS
IwlVifSetRates(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG RateMask)
{
    Adapter->TxRateMask = RateMask;
    return STATUS_SUCCESS;
}

static
VOID
IwlScanAddChannel(
    _Inout_ PUCHAR Cmd,
    _Inout_ PULONG Count,
    _In_ UCHAR Channel,
    _In_ ULONG SsidBitmap)
{
    PUCHAR Cfg;

    if (*Count >= IWL_SCAN_MAX_CHANNELS)
        return;

    Cfg = Cmd + IWL_SCAN_CHAN_CFG + *Count * IWL_SCAN_CHAN_CFG_SIZE;
    IwlPutLe32(Cfg, SsidBitmap | ((ULONG)IwlBandOf(Channel) << IWL_SCAN_CHAN_BAND_SHIFT));
    Cfg[4] = Channel;
    Cfg[5] = 0;
    Cfg[6] = 1;
    Cfg[7] = 0;
    (*Count)++;
}

static
VOID
IwlScanBuildProbe(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PUCHAR Cmd)
{
    PUCHAR Buf = Cmd + IWL_SCAN_PREQ_BUF;
    ULONG Offset = 0;

    Buf[0] = DOT11_FC0_TYPE_MGMT | DOT11_SUBTYPE_PROBE_REQ;
    RtlFillMemory(Buf + 4, IWL_ADDRESS_LENGTH, 0xff);
    RtlCopyMemory(Buf + 10, Adapter->CurrentAddress, IWL_ADDRESS_LENGTH);
    RtlFillMemory(Buf + 16, IWL_ADDRESS_LENGTH, 0xff);
    Offset = DOT11_HEADER_LENGTH;
    Buf[Offset++] = DOT11_IE_SSID;
    Buf[Offset++] = 0;
    IwlPutLe16(Cmd + IWL_SCAN_PREQ_MAC_HEADER, 0);
    IwlPutLe16(Cmd + IWL_SCAN_PREQ_MAC_HEADER + 2, Offset);

    IwlPutLe16(Cmd + IWL_SCAN_PREQ_BAND_DATA, Offset);
    IwlPutLe16(Cmd + IWL_SCAN_PREQ_BAND_DATA + 2, sizeof(IwlProbeRates2G));
    RtlCopyMemory(Buf + Offset, IwlProbeRates2G, sizeof(IwlProbeRates2G));
    Offset += sizeof(IwlProbeRates2G);

    IwlPutLe16(Cmd + IWL_SCAN_PREQ_BAND_DATA + 4, Offset);
    IwlPutLe16(Cmd + IWL_SCAN_PREQ_BAND_DATA + 6, sizeof(IwlProbeRates5G));
    RtlCopyMemory(Buf + Offset, IwlProbeRates5G, sizeof(IwlProbeRates5G));
    Offset += sizeof(IwlProbeRates5G);

    IwlPutLe16(Cmd + IWL_SCAN_PREQ_BAND_DATA + 8, Offset);
    IwlPutLe16(Cmd + IWL_SCAN_PREQ_BAND_DATA + 10, 0);

    IwlPutLe16(Cmd + IWL_SCAN_PREQ_COMMON, Offset);
    IwlPutLe16(Cmd + IWL_SCAN_PREQ_COMMON + 2, sizeof(IwlTpcReport));
    RtlCopyMemory(Buf + Offset, IwlTpcReport, sizeof(IwlTpcReport));
}

NTSTATUS
IwlFirmwareScan(
    _In_ PIWL_ADAPTER Adapter,
    _In_opt_ PDOT11_SSID Ssid)
{
    BOOLEAN Directed = Ssid && Ssid->uSSIDLength && Ssid->uSSIDLength <= DOT11_SSID_MAX_LENGTH;
    ULONG Count = 0, i, Bitmap = Directed ? 1 : 0;
    NTSTATUS Status;
    PUCHAR Cmd;

    if (!Adapter->MacAdded || Adapter->FirmwareDead)
        return STATUS_DEVICE_NOT_READY;

    Cmd = IwlAllocate(IWL_SCAN_CMD_SIZE);
    if (!Cmd)
        return STATUS_INSUFFICIENT_RESOURCES;

    IwlPutLe32(Cmd + IWL_SCAN_UID, ++Adapter->ScanUid);
    IwlPutLe32(Cmd + IWL_SCAN_OOC_PRIORITY, IWL_SCAN_PRIORITY_EXT_6);

    IwlPutLe16(Cmd + IWL_SCAN_GEN_FLAGS, IWL_SCAN_GEN_FLAGS_PASS_ALL | IWL_SCAN_GEN_FLAGS_ADWELL |
                                         (Directed ? IWL_SCAN_GEN_FLAGS_ALL_RX : 0));
    Cmd[IWL_SCAN_GEN_START_LINK] = IWL_LINK_FW_ID;
    Cmd[IWL_SCAN_GEN_ACTIVE_DWELL] = IWL_SCAN_DWELL_ACTIVE;
    Cmd[IWL_SCAN_GEN_ACTIVE_DWELL + 1] = IWL_SCAN_DWELL_ACTIVE;
    Cmd[IWL_SCAN_GEN_ADWELL_2G] = 2;
    Cmd[IWL_SCAN_GEN_ADWELL_5G] = 8;
    Cmd[IWL_SCAN_GEN_ADWELL_SOCIAL] = 10;
    IwlPutLe16(Cmd + IWL_SCAN_GEN_MAX_BUDGET, Directed ? 100 : 300);
    IwlPutLe32(Cmd + IWL_SCAN_GEN_PRIORITY, IWL_SCAN_PRIORITY_EXT_6);
    Cmd[IWL_SCAN_GEN_PASSIVE_DWELL] = IWL_SCAN_DWELL_PASSIVE;
    Cmd[IWL_SCAN_GEN_PASSIVE_DWELL + 1] = IWL_SCAN_DWELL_PASSIVE;

    Cmd[IWL_SCAN_CHAN_FLAGS] = IWL_SCAN_CHAN_FLAG_ORDER;
    Cmd[IWL_SCAN_CHAN_N_APS] = 10;
    Cmd[IWL_SCAN_CHAN_N_APS + 1] = 2;
    for (i = 0; i < Adapter->Channels2GCount; i++)
        IwlScanAddChannel(Cmd, &Count, Adapter->Channels2G[i], Bitmap);
    for (i = 0; i < Adapter->Channels5GCount; i++)
        IwlScanAddChannel(Cmd, &Count, Adapter->Channels5G[i], Bitmap);
    Cmd[IWL_SCAN_CHAN_COUNT] = (UCHAR)Count;

    IwlPutLe16(Cmd + IWL_SCAN_PERIODIC, 0);
    Cmd[IWL_SCAN_PERIODIC + 2] = 1;

    IwlScanBuildProbe(Adapter, Cmd);
    if (Directed)
    {
        Cmd[IWL_SCAN_DIRECT] = DOT11_IE_SSID;
        Cmd[IWL_SCAN_DIRECT + 1] = (UCHAR)Ssid->uSSIDLength;
        RtlCopyMemory(Cmd + IWL_SCAN_DIRECT + 2, Ssid->ucSSID, Ssid->uSSIDLength);
    }

    IwlArmNotification(Adapter, IWL_GRP_LEGACY, IWL_CMD_SCAN_COMPLETE_UMAC);
    Status = IwlSendCommand(Adapter, IWL_GRP_LONG, IWL_CMD_SCAN_REQ_UMAC, Cmd, IWL_SCAN_CMD_SIZE, NULL, 0, NULL);
    IwlFree(Cmd);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: scan request failed 0x%08lx\n", Status);
        return Status;
    }

    Status = IwlWaitNotification(Adapter, IWL_SCAN_TIMEOUT_MS);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: scan did not complete 0x%08lx\n", Status);
        return Status;
    }

    DPRINT1("IWLBE: scan of %lu channels finished, status %u\n", Count,
            Adapter->NotifLength > IWL_SCAN_COMPLETE_STATUS ? Adapter->NotifData[IWL_SCAN_COMPLETE_STATUS] : 0);
    return STATUS_SUCCESS;
}

static
ULONG
IwlRateFlags(
    _In_ PIWL_ADAPTER Adapter,
    _In_ BOOLEAN Lowest)
{
    if (Lowest)
        return (Adapter->CurrentChannel > 14 ? IWL_RATE_MOD_OFDM : IWL_RATE_MOD_CCK) | IWL_RATE_ANT_A;

    if (Adapter->CurrentChannel > 14 || (Adapter->TxRateMask & IWL_RATE_MASK_OFDM) || !Adapter->TxRateMask)
        return IWL_RATE_MOD_OFDM | 4 | IWL_RATE_ANT_A;

    return IWL_RATE_MOD_CCK | 3 | IWL_RATE_ANT_A;
}

NTSTATUS
IwlTxFrame(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length,
    _In_ BOOLEAN Management,
    _In_ BOOLEAN Wait)
{
    UCHAR Header[40];
    ULONG HeaderLength, Waited;
    BOOLEAN Group;
    NTSTATUS Status;
    USHORT Sequence;

    if (Length < DOT11_HEADER_LENGTH || Length > IWL_MAX_80211_FRAME)
        return STATUS_INVALID_PARAMETER;

    HeaderLength = IwlFrameHeaderLength(Frame, Length);
    if (HeaderLength > sizeof(Header) || HeaderLength > Length)
        return STATUS_INVALID_PARAMETER;

    RtlCopyMemory(Header, Frame, HeaderLength);
    NdisAcquireSpinLock(&Adapter->TxLock);
    Sequence = Adapter->TxSequence++;
    NdisReleaseSpinLock(&Adapter->TxLock);
    IwlPutLe16(Header + 22, (ULONG)(Sequence & 0xFFF) << 4);

    Group = (Frame[4] & 0x01) != 0;
    /* The room of a full queue is made by the transmit responses, which the worker dispatches in the
     * pass before every pump: a caller on another thread may wait for them (the command thread's
     * management frames), the worker's own pump (iwlbe.c IwlTxPump, through IwlSendNetBuffer) must
     * not, it is the one to dispatch them next.  A sleep is a clock tick at least */
    for (Waited = 0;; Waited++)
    {
        Status = IwlQueueFrame(Adapter, Management ? &Adapter->MgmtQueue : &Adapter->DataQueue,
                               Header, HeaderLength, Frame + HeaderLength, Length - HeaderLength,
                               IwlRateFlags(Adapter, Management || Group),
                               IWL_TX_FLAGS_CMD_RATE | IWL_TX_FLAGS_ENCRYPT_DIS);
        if (Status != STATUS_DEVICE_BUSY || !Wait || Waited >= IWL_TX_RETRY_MS ||
           KeGetCurrentIrql() > PASSIVE_LEVEL)
            break;
        IwlSleep(1);
    }

    if (NT_SUCCESS(Status))
        Adapter->TxBytes += Length;
    return Status;
}
