/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Firmware notifications, receive path and transmit encryption
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#include "iwlbe.h"
#include <rsna_ccmp.h>

#define NDEBUG
#include <debug.h>

#define IWL_RX_MIC_CRC_LEN(Flags1)      ((((Flags1) & 0xF0) >> 4) << 1)
#define IWL_RX_BAND(Value)              (((Value) & 0xC0) >> 6)
#define IWL_MIN_FRAME_LENGTH            10

static
BOOLEAN
IwlDecryptData(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_updates_bytes_(*Length) PUCHAR Frame,
    _Inout_ PULONG Length)
{
    ULONG HeaderLength = IwlFrameHeaderLength(Frame, *Length);
    PUCHAR Body = Frame + HeaderLength;
    BOOLEAN Group = (Frame[4] & 0x01) != 0;
    ULONGLONG Pn = 0, *LastPn;
    UCHAR KeyId, Tk[16];
    BOOLEAN Valid;

    if (!HeaderLength || *Length < HeaderLength + RSNA_CCMP_HDR_LEN + RSNA_CCMP_MIC_LEN)
        return FALSE;
    KeyId = Body[3] >> 6;

    NdisAcquireSpinLock(&Adapter->Lock);
    Valid = Adapter->SoftwareCrypto && (Group ? Adapter->GroupKeyValid[KeyId] : Adapter->MgmtKeyValid);
    if (Valid)
        RtlCopyMemory(Tk, Group ? Adapter->GroupKey[KeyId] : Adapter->MgmtTk, sizeof(Tk));
    NdisReleaseSpinLock(&Adapter->Lock);
    if (!Valid)
        return FALSE;

    Valid = RsnaCcmpDecrypt(Tk, Frame, HeaderLength, Body, *Length - HeaderLength, Body, &Pn) == 0;
    RtlSecureZeroMemory(Tk, sizeof(Tk));
    if (!Valid)
        return FALSE;

    NdisAcquireSpinLock(&Adapter->Lock);
    LastPn = Group ? &Adapter->GroupRxPn[KeyId] : &Adapter->DataRxPn;
    Valid = Pn > *LastPn;
    if (Valid)
        *LastPn = Pn;
    NdisReleaseSpinLock(&Adapter->Lock);
    if (!Valid)
        return FALSE;

    Frame[1] &= ~DOT11_FC1_PROTECTED;
    *Length -= RSNA_CCMP_HDR_LEN + RSNA_CCMP_MIC_LEN;
    return TRUE;
}

static
VOID
IwlHandleRxMpdu(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) PUCHAR Payload,
    _In_ ULONG Length)
{
    IWL_RX_MPDU_LAYOUT Layout;
    PUCHAR Frame;
    ULONG FrameLength, Status, MicCrc, Words[16], i;
    UCHAR Band, Channel, NotifVersion;
    LONG Rssi;

    /* the descriptor's layout by the notification version the image declares (iwlrxmpdu.h): the
     * energy and the channel come from the same descriptor as the band and the status */
    NotifVersion = IwlFirmwareNotifVer(&Adapter->Fw, IWL_GRP_LEGACY, IWL_CMD_RX_MPDU);
    IwlRxMpduLayout(NotifVersion, &Layout);
    if (Length < Layout.Size)
        return;

    /* the first frame of every scan, its descriptor whole: the energies and the channel as the
     * firmware wrote them for the scan list's rssi (one line a scan) */
    if (Adapter->RxLoggedScan != Adapter->ScanUid)
    {
        Adapter->RxLoggedScan = Adapter->ScanUid;
        for (i = 0; i < RTL_NUMBER_OF(Words) && i * 4 + 4 <= Length; i++)
            Words[i] = IwlLe32(Payload + i * 4);
        for (; i < RTL_NUMBER_OF(Words); i++)
            Words[i] = 0;
        DPRINT1("IWLBE: rx mpdu descriptor (scan %lu, first frame, notification version %u, %lu bytes): "
                "%08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx\n",
                Adapter->ScanUid, (ULONG)NotifVersion, Layout.Size,
                Words[0], Words[1], Words[2], Words[3], Words[4], Words[5], Words[6], Words[7],
                Words[8], Words[9], Words[10], Words[11], Words[12], Words[13], Words[14], Words[15]);
    }

    FrameLength = IwlLe16(Payload + IWL_RX_MPDU_LEN);
    if (FrameLength > Length - Layout.Size)
    {
        Adapter->RxError++;
        return;
    }

    Status = IwlLe32(Payload + IWL_RX_MPDU_STATUS);
    if (!(Status & IWL_RX_MPDU_STATUS_CRC_OK) || !(Status & IWL_RX_MPDU_STATUS_OVERRUN_OK))
    {
        Adapter->RxError++;
        return;
    }

    Band = (UCHAR)IWL_RX_BAND(Payload[IWL_RX_MPDU_PHY_BAND]);
    Channel = Payload[Layout.Channel];
    if (Band != IWL_PHY_BAND_24 && Band != IWL_PHY_BAND_5)
        return;

    Frame = Payload + Layout.Size;
    if (FrameLength < IWL_MIN_FRAME_LENGTH)
        return;

    /* The device inserts 2 bytes of padding after a header that is not a multiple of 4 */
    if (Payload[IWL_RX_MPDU_FLAGS2] & IWL_RX_MPDU_FLAGS2_PAD)
    {
        ULONG HeaderLength = IwlFrameHeaderLength(Frame, FrameLength);

        if (!HeaderLength || FrameLength < HeaderLength + 2)
            return;
        RtlMoveMemory(Frame + 2, Frame, HeaderLength);
        Frame += 2;
        FrameLength -= 2;
    }

    MicCrc = IWL_RX_MIC_CRC_LEN(Payload[IWL_RX_MPDU_FLAGS1]);
    if (FrameLength > MicCrc)
        FrameLength -= MicCrc;
    if (FrameLength < IWL_MIN_FRAME_LENGTH)
        return;

    /* the signal as the reference derives it (mvm/rxmq.c iwl_mvm_get_signal_strength): the
     * greater of the two chains' energies, negated; no chain is -128 */
    Rssi = IwlRxMpduSignal(Payload[Layout.EnergyA], Payload[Layout.EnergyB]);
    Adapter->RxChannel = Channel;

    switch (Frame[0] & DOT11_FC0_TYPE_MASK)
    {
        case DOT11_FC0_TYPE_MGMT:
            IwlMlmeReceive(Adapter, Frame, FrameLength, Rssi, FALSE);
            break;

        case DOT11_FC0_TYPE_DATA:
            if ((Frame[1] & DOT11_FC1_PROTECTED) && !IwlDecryptData(Adapter, Frame, &FrameLength))
            {
                Adapter->RxError++;
                break;
            }
            IwlReceiveData(Adapter, Frame, FrameLength, Rssi, 0);
            break;

        default:
            break;
    }
}

static
VOID
IwlHandleTxResponse(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Payload,
    _In_ ULONG Length)
{
    ULONG FrameCount, Status;
    USHORT Queue, Ssn;

    if (Length < IWL_TX_RESP_STATUS + 4)
        return;

    FrameCount = Payload[IWL_TX_RESP_FRAME_COUNT];
    Queue = IwlLe16(Payload + IWL_TX_RESP_QUEUE);
    Status = IwlLe32(Payload + IWL_TX_RESP_STATUS) & IWL_TX_STATUS_MASK;
    if (Status != IWL_TX_STATUS_SUCCESS)
        Adapter->TxError++;

    if (Length < IWL_TX_RESP_STATUS + 4 * FrameCount + 4)
        return;
    Ssn = (USHORT)(IwlLe32(Payload + IWL_TX_RESP_STATUS + 4 * FrameCount) & 0xFFFF);
    IwlReclaimTx(Adapter, Queue, Ssn);
}

VOID
IwlHandlePacket(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) PUCHAR Packet,
    _In_ ULONG Length)
{
    UCHAR Command = Packet[4], Group = Packet[5];
    PUCHAR Payload = Packet + 8;
    ULONG PayloadLength = Length - 8;

    if (Length < 8)
        return;

    if (Group == IWL_GRP_LEGACY || Group == IWL_GRP_LONG)
    {
        switch (Command)
        {
            case IWL_CMD_RX_MPDU:
                IwlHandleRxMpdu(Adapter, Payload, PayloadLength);
                return;

            case IWL_CMD_TX:
                IwlHandleTxResponse(Adapter, Payload, PayloadLength);
                return;

            case IWL_CMD_SCAN_ITERATION_COMPLETE:
            case IWL_CMD_SCAN_COMPLETE_UMAC:
                return;

            default:
                break;
        }
    }
    else if (Group == IWL_GRP_MAC_CONF)
    {
        switch (Command)
        {
            case IWL_CMD_MISSED_BEACONS:
                DPRINT1("IWLBE: firmware reports missed beacons\n");
                return;

            case IWL_CMD_SESSION_PROTECTION_NOTIF:
                return;

            default:
                break;
        }
    }

    DPRINT("IWLBE: unhandled notification group %u command 0x%02x length %lu\n",
           Group, Command, PayloadLength);
}

/* The protection of a frame about to go out (iwlsec.h IwlTxProtection), decided under the lock from the
 * stored privacy exemption list and the keys; a frame that is protected gets the pairwise key and
 * the next transmit PN, the same lock held */
IWL_TX_PROTECT
IwlFrameProtection(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length,
    _In_ ULONG HeaderLength,
    _In_ USHORT SendAction,
    _Out_writes_bytes_(16) PUCHAR Tk,
    _Out_ PULONGLONG Pn)
{
    IWL_TX_SECURITY Security;
    IWL_TX_PROTECT Protect;

    NdisAcquireSpinLock(&Adapter->Lock);
    Security.List = Adapter->PrivacyExemption;
    Security.ListCount = Adapter->PrivacyExemptionCount;
    Security.PairwiseKey = Adapter->SoftwareCrypto && Adapter->MgmtKeyValid;
    Security.Pmf = Adapter->PmfActive;
    Protect = IwlTxProtection(&Security, Frame, Length, HeaderLength, SendAction);
    if (Protect == IwlTxCcmp)
    {
        *Pn = ++Adapter->MgmtTxPn;
        RtlCopyMemory(Tk, Adapter->MgmtTk, 16);
    }
    NdisReleaseSpinLock(&Adapter->Lock);
    return Protect;
}

static
VOID
IwlEncryptData(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_updates_bytes_(*Length + RSNA_CCMP_HDR_LEN + RSNA_CCMP_MIC_LEN) PUCHAR Frame,
    _Inout_ PULONG Length,
    _In_ USHORT SendAction)
{
    ULONG HeaderLength, BodyLength;
    ULONGLONG Pn = 0;
    UCHAR Tk[16];

    HeaderLength = IwlFrameHeaderLength(Frame, *Length);
    if (!HeaderLength)
        return;

    /* EAPOL goes out plain whatever the sender says (iwlsec.h); the firmware encrypts nothing */
    if (IwlFrameProtection(Adapter, Frame, *Length, HeaderLength, SendAction, Tk, &Pn) != IwlTxCcmp)
        return;

    BodyLength = *Length - HeaderLength;
    RtlMoveMemory(Frame + HeaderLength + RSNA_CCMP_HDR_LEN, Frame + HeaderLength, BodyLength);
    Frame[1] |= DOT11_FC1_PROTECTED;
    RsnaCcmpEncrypt(Tk, Frame, HeaderLength, Pn, 0,
                    Frame + HeaderLength + RSNA_CCMP_HDR_LEN, BodyLength,
                    Frame + HeaderLength);
    RtlSecureZeroMemory(Tk, sizeof(Tk));
    *Length += RSNA_CCMP_HDR_LEN + RSNA_CCMP_MIC_LEN;
}

NTSTATUS
IwlSendNetBuffer(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PNET_BUFFER NetBuffer,
    _In_ USHORT SendAction)
{
    ULONG Length = NET_BUFFER_DATA_LENGTH(NetBuffer);
    PUCHAR Storage = Adapter->TxFrame, Data;
    NTSTATUS Status;

    if (Length < DOT11_HEADER_LENGTH || Length > IWL_MAX_80211_FRAME)
    {
        IwlLogSendFailure(Adapter, __FILE__, __LINE__, STATUS_INVALID_PARAMETER);
        return STATUS_INVALID_PARAMETER;
    }

    Data = NdisGetDataBuffer(NetBuffer, Length, Storage, 1, 0);
    if (!Data)
    {
        IwlLogSendFailure(Adapter, __FILE__, __LINE__, STATUS_INVALID_PARAMETER);
        return STATUS_INVALID_PARAMETER;
    }
    if (Data != Storage)
        RtlCopyMemory(Storage, Data, Length);

    IwlEncryptData(Adapter, Storage, &Length, SendAction);

    /* no wait for a full queue: the pump is the worker's own, the next pass makes the room
     * (iwlbe.c IwlTxPump); the bytes are counted by IwlTxFrame when the frame is queued */
    Status = IwlTxFrame(Adapter, Storage, Length, FALSE, FALSE);
    if (!NT_SUCCESS(Status) && Status != STATUS_DEVICE_BUSY)
        IwlLogSendFailure(Adapter, __FILE__, __LINE__, Status);
    return Status;
}
