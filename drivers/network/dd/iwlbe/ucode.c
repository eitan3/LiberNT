/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Firmware loading, boot sequence and runtime configuration
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#include "iwlbe.h"

#define NDEBUG
#include <debug.h>

#define IWL_PNVM_TIMEOUT_MS             1000
#define IWL_MCC_WORLD                   (('Z' << 8) | 'Z')

static const UCHAR IwlDefaultChannels5G[] =
{
    36, 40, 44, 48, 52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144,
    149, 153, 157, 161, 165
};

NTSTATUS
IwlLoadFirmwareFile(
    _In_ PIWL_ADAPTER Adapter)
{
    FILE_STANDARD_INFORMATION FileInfo;
    OBJECT_ATTRIBUTES Attributes;
    IO_STATUS_BLOCK IoStatus;
    UNICODE_STRING Path;
    HANDLE Handle;
    NTSTATUS Status;
    PUCHAR Buffer;
    ULONG Length;

    if (Adapter->Fw.File)
        return STATUS_SUCCESS;

    RtlInitUnicodeString(&Path, IWL_FIRMWARE_PATH);
    InitializeObjectAttributes(&Attributes, &Path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    Status = ZwCreateFile(&Handle, GENERIC_READ | SYNCHRONIZE, &Attributes, &IoStatus, NULL,
                          FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
                          FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE, NULL, 0);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: firmware %ws unavailable 0x%08lx\n", IWL_FIRMWARE_PATH, Status);
        return Status;
    }

    Status = ZwQueryInformationFile(Handle, &IoStatus, &FileInfo, sizeof(FileInfo), FileStandardInformation);
    if (!NT_SUCCESS(Status) ||
        FileInfo.EndOfFile.QuadPart <= IWL_UCODE_TLV_START ||
        FileInfo.EndOfFile.QuadPart > IWL_FIRMWARE_MAX_SIZE)
    {
        ZwClose(Handle);
        return NT_SUCCESS(Status) ? STATUS_INVALID_IMAGE_FORMAT : Status;
    }

    Length = (ULONG)FileInfo.EndOfFile.QuadPart;
    Buffer = ExAllocatePoolWithTag(NonPagedPool, Length, IWL_TAG);
    if (!Buffer)
    {
        ZwClose(Handle);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Status = ZwReadFile(Handle, NULL, NULL, NULL, &IoStatus, Buffer, Length, NULL, NULL);
    ZwClose(Handle);
    if (!NT_SUCCESS(Status) || IoStatus.Information != Length)
    {
        ExFreePoolWithTag(Buffer, IWL_TAG);
        return NT_SUCCESS(Status) ? STATUS_END_OF_FILE : Status;
    }

    Adapter->Fw.File = Buffer;
    Adapter->Fw.FileLength = Length;
    Status = IwlParseFirmware(&Adapter->Fw);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: firmware file is not a valid image\n");
        ExFreePoolWithTag(Buffer, IWL_TAG);
        RtlZeroMemory(&Adapter->Fw, sizeof(Adapter->Fw));
        return Status;
    }

    Adapter->ValidTxChains = (UCHAR)((Adapter->Fw.PhyConfig >> IWL_FW_PHY_CFG_TX_CHAIN_POS) & 0xF);
    Adapter->ValidRxChains = (UCHAR)((Adapter->Fw.PhyConfig >> IWL_FW_PHY_CFG_RX_CHAIN_POS) & 0xF);
    if (!Adapter->ValidTxChains)
        Adapter->ValidTxChains = 1;
    if (!Adapter->ValidRxChains)
        Adapter->ValidRxChains = 1;

    DPRINT1("IWLBE: firmware version %lu, %lu sections, IML %lu bytes, PNVM %lu bytes, phy 0x%08lx\n",
            Adapter->Fw.Version, Adapter->Fw.SectionCount, Adapter->Fw.ImlLength,
            Adapter->Fw.PnvmLength, Adapter->Fw.PhyConfig);
    return STATUS_SUCCESS;
}

static
BOOLEAN
IwlValidAddress(
    _In_reads_bytes_(IWL_ADDRESS_LENGTH) const UCHAR *Address)
{
    static const UCHAR Zero[IWL_ADDRESS_LENGTH] = { 0 };
    static const UCHAR Ones[IWL_ADDRESS_LENGTH] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

    return !(Address[0] & 0x01) &&
           !RtlEqualMemory(Address, Zero, IWL_ADDRESS_LENGTH) &&
           !RtlEqualMemory(Address, Ones, IWL_ADDRESS_LENGTH);
}

static
VOID
IwlFlipAddress(
    _In_ ULONG Low,
    _In_ ULONG High,
    _Out_writes_bytes_(IWL_ADDRESS_LENGTH) PUCHAR Address)
{
    Address[0] = (UCHAR)(Low >> 24);
    Address[1] = (UCHAR)(Low >> 16);
    Address[2] = (UCHAR)(Low >> 8);
    Address[3] = (UCHAR)Low;
    Address[4] = (UCHAR)(High >> 8);
    Address[5] = (UCHAR)High;
}

VOID
IwlReadMacAddress(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Address[IWL_ADDRESS_LENGTH];

    IwlFlipAddress(IwlRead32(Adapter, CSR_MAC_ADDR0_STRAP), IwlRead32(Adapter, CSR_MAC_ADDR1_STRAP), Address);
    if (!IwlValidAddress(Address))
        IwlFlipAddress(IwlRead32(Adapter, CSR_MAC_ADDR0_OTP), IwlRead32(Adapter, CSR_MAC_ADDR1_OTP), Address);

    if (!IwlValidAddress(Address))
    {
        DPRINT1("IWLBE: no valid MAC address in the device, using a local one\n");
        Address[0] = 0x02;
        Address[1] = 0x00;
        Address[2] = 0x86;
        Address[3] = (UCHAR)(Adapter->HwRev >> 8);
        Address[4] = (UCHAR)Adapter->HwRev;
        Address[5] = 0x01;
    }

    RtlCopyMemory(Adapter->PermanentAddress, Address, IWL_ADDRESS_LENGTH);
    RtlCopyMemory(Adapter->CurrentAddress, Address, IWL_ADDRESS_LENGTH);
}

static
NTSTATUS
IwlWaitAlive(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;

    IwlArmNotification(Adapter, IWL_GRP_LEGACY, IWL_CMD_ALIVE);
    Status = IwlKickFirmware(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;

    return IwlWaitAliveKicked(Adapter);
}

/* Where the boot stands while the firmware comes up: the sample times of IwlWaitAliveKicked after the kick */
static const ULONG IwlBootSamplesMs[] = { 300, 1000, 2000, 3000, 4000 };

/* The ALIVE wait after the kick (IwlWaitAlive, or the restart of mlme.c IwlRestartFirmware): the
 * status word of the receive ring sampled every millisecond by stalling for the first
 * IWL_RX_SAMPLE_MS (lines only while its closed count changes, IwlLogRxSample), then one
 * control-register line at each of these times after the kick, the wait in slices so the lines come
 * whether or not ALIVE arrives, up to the alive timeout; the peripheral snapshot is taken only at the
 * end of an unsuccessful wait, nothing reaches a peripheral while the firmware boots */
NTSTATUS
IwlWaitAliveKicked(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;
    USHORT AliveStatus;
    ULONG i, Elapsed;

    /* the receive status word every millisecond: one memory read per sample, nothing else until
     * the closed count changes; the stall is bounded by the window, the wait follows */
    while ((Elapsed = IwlMillisecondsSince(Adapter, Adapter->KickTick)) < IWL_RX_SAMPLE_MS &&
           !InterlockedCompareExchange(&Adapter->Wait.Delivered, 0, 0) && !Adapter->FirmwareDead)
    {
        IwlLogRxSample(Adapter, Elapsed);
        KeStallExecutionProcessor(1000);
    }

    Status = STATUS_IO_TIMEOUT;
    for (i = 0; i < RTL_NUMBER_OF(IwlBootSamplesMs); i++)
    {
        IwlLogRxSample(Adapter, IwlMillisecondsSince(Adapter, Adapter->KickTick));
        Elapsed = IwlMillisecondsSince(Adapter, Adapter->KickTick);
        if (IwlBootSamplesMs[i] > Elapsed)
        {
            Status = IwlWaitNotificationEx(Adapter, IwlBootSamplesMs[i] - Elapsed, FALSE);
            if (Status != STATUS_IO_TIMEOUT)
                break;
        }
        IwlLogBootSample(Adapter, IwlBootSamplesMs[i]);
    }
    if (Status == STATUS_IO_TIMEOUT)
    {
        Elapsed = IwlMillisecondsSince(Adapter, Adapter->KickTick);
        if (Elapsed < IWL_ALIVE_TIMEOUT_MS)
            Status = IwlWaitNotification(Adapter, IWL_ALIVE_TIMEOUT_MS - Elapsed);
    }

    if (!NT_SUCCESS(Status))
    {
        Adapter->Loading = FALSE;
        DPRINT1("IWLBE: no ALIVE from firmware (0x%08lx) isr %lu dpc %lu\n",
                Status, (ULONG)Adapter->IsrEntries, (ULONG)Adapter->DpcEntries);
        IwlLogBootState(Adapter, "no ALIVE");
        IwlLogBootEnd(Adapter);
        return Status;
    }

    AliveStatus = IwlLe16(Adapter->NotifData);
    IwlNoteAliveErrorTables(Adapter);
    if (Adapter->NotifLength < IWL_ALIVE_SKU_ID + 12 || AliveStatus != IWL_ALIVE_STATUS_OK)
    {
        DPRINT1("IWLBE: firmware reported ALIVE status 0x%04x (%lu bytes)\n", AliveStatus, Adapter->NotifLength);
        return STATUS_DEVICE_HARDWARE_ERROR;
    }

    /* the SKU id is in the notification from version 6 on (mvm/fw.c iwl_alive_fn) */
    if (IwlFirmwareNotifVer(&Adapter->Fw, IWL_GRP_LEGACY, IWL_CMD_ALIVE) >= 6)
    {
        Adapter->SkuId[0] = IwlLe32(Adapter->NotifData + IWL_ALIVE_SKU_ID);
        Adapter->SkuId[1] = IwlLe32(Adapter->NotifData + IWL_ALIVE_SKU_ID + 4);
        Adapter->SkuId[2] = IwlLe32(Adapter->NotifData + IWL_ALIVE_SKU_ID + 8);
    }
    IwlFirmwareAlive(Adapter);
    DPRINT1("IWLBE: firmware alive, sku %08lx %08lx %08lx\n", Adapter->SkuId[0], Adapter->SkuId[1], Adapter->SkuId[2]);
    return STATUS_SUCCESS;
}

static
NTSTATUS
IwlLoadPnvm(
    _In_ PIWL_ADAPTER Adapter)
{
    IWL_SECTION *Chunks;
    NTSTATUS Status;
    ULONG Count;

    if (!Adapter->SkuId[0] && !Adapter->SkuId[1] && !Adapter->SkuId[2])
        return STATUS_SUCCESS;

    Chunks = IwlAllocate(sizeof(IWL_SECTION) * IWL_PNVM_MAX_CHUNKS);
    if (!Chunks)
        return STATUS_INSUFFICIENT_RESOURCES;

    Count = IwlParsePnvm(Adapter->Fw.Pnvm, Adapter->Fw.PnvmLength, Adapter->SkuId,
                         CSR_HW_REV_TYPE(Adapter->HwRev), CSR_HW_RFID_TYPE(Adapter->HwRfId), Chunks);
    if (Count)
    {
        Status = IwlLoadPnvmDram(Adapter, Chunks, Count);
        if (!NT_SUCCESS(Status))
        {
            IwlFree(Chunks);
            return Status;
        }
    }
    else
    {
        DPRINT1("IWLBE: no PNVM section for this SKU and radio\n");
    }
    IwlFree(Chunks);

    IwlArmNotification(Adapter, IWL_GRP_REGULATORY, IWL_CMD_PNVM_INIT_COMPLETE);
    IwlWritePrph(Adapter, UREG_DOORBELL_TO_ISR6 + IWL_UMAC_PRPH_OFFSET, UREG_DOORBELL_TO_ISR6_PNVM);
    Status = IwlWaitNotification(Adapter, IWL_PNVM_TIMEOUT_MS);
    if (!NT_SUCCESS(Status))
        DPRINT1("IWLBE: PNVM was not accepted 0x%08lx\n", Status);
    else
        DPRINT1("IWLBE: PNVM accepted, %ld frames so far\n",
                InterlockedCompareExchange(&Adapter->RxFrameLines, 0, 0));
    return Status;
}

static
NTSTATUS
IwlRunInitSequence(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Init[4];
    NTSTATUS Status;

    IwlArmNotification(Adapter, IWL_GRP_LEGACY, IWL_CMD_INIT_COMPLETE);

    /* the reference's init sequence for this family (mvm/fw.c iwl_run_unified_mvm_ucode,
     * cfg/bz.c iwl_bz_mac_cfg and iwl_gl_mac_cfg): INIT_EXTENDED_CFG with the NVM flag, then
     * NVM_ACCESS_COMPLETE (a reserved word, CMD_SEND_IN_RFKILL there), then the wait for
     * INIT_COMPLETE; no PHY configuration goes out in between: iwl_send_phy_cfg_cmd returns
     * before it builds anything when the ucode is unified (iwl_mvm_has_unified_ucode, the device
     * families from 22000 on, BZ among them: mvm_mvm.h:1508-1511, iwl-config.h's family order) and
     * the device has no tx_with_siso_diversity (cfg/bz.c sets none), and the PHY flag of
     * INIT_EXTENDED_CFG is added only for a device with that diversity (mvm/fw.c:611-612) */
    IwlPutLe32(Init, IWL_INIT_NVM);
    Status = IwlSendCommand(Adapter, IWL_GRP_SYSTEM, IWL_CMD_INIT_EXTENDED_CFG, Init, sizeof(Init), NULL, 0, NULL);
    if (!NT_SUCCESS(Status))
        return Status;

    RtlZeroMemory(Init, sizeof(Init));
    Status = IwlSendCommand(Adapter, IWL_GRP_REGULATORY, IWL_CMD_NVM_ACCESS_COMPLETE, Init, IWL_NVM_ACCESS_COMPLETE_SIZE, NULL, 0, NULL);
    if (!NT_SUCCESS(Status))
        return Status;

    Status = IwlWaitNotification(Adapter, IWL_INIT_TIMEOUT_MS);
    if (!NT_SUCCESS(Status))
        DPRINT1("IWLBE: no INIT_COMPLETE 0x%08lx\n", Status);
    return Status;
}

static
VOID
IwlUpdateChannels(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Response,
    _In_ ULONG Length,
    _In_ ULONG Header)
{
    ULONG Count, i, Flags, Channel;

    Adapter->Channels2GCount = 0;
    Adapter->Channels5GCount = 0;

    if (Length >= Header)
    {
        Count = IwlLe32(Response + Header - 4);
        Count = min(Count, (Length - Header) / 4);
        for (i = 0; i < Count; i++)
        {
            Flags = IwlLe32(Response + Header + 4 * i);
            if (!(Flags & IWL_NVM_CHANNEL_VALID))
                continue;
            if (i < 14)
            {
                if (i < 13 && Adapter->Channels2GCount < RTL_NUMBER_OF(Adapter->Channels2G))
                    Adapter->Channels2G[Adapter->Channels2GCount++] = (UCHAR)(i + 1);
                continue;
            }
            if (i < 14 + 28)
                Channel = 36 + 4 * (i - 14);
            else if (i < 14 + 37)
                Channel = 149 + 4 * (i - 14 - 28);
            else
                break;
            if (Channel <= 165 && Adapter->Channels5GCount < RTL_NUMBER_OF(Adapter->Channels5G))
                Adapter->Channels5G[Adapter->Channels5GCount++] = (UCHAR)Channel;
        }
    }

    if (!Adapter->Channels2GCount)
    {
        for (i = 0; i < 11; i++)
            Adapter->Channels2G[i] = (UCHAR)(i + 1);
        Adapter->Channels2GCount = 11;
    }
    if (!Adapter->Channels5GCount)
    {
        RtlCopyMemory(Adapter->Channels5G, IwlDefaultChannels5G, sizeof(IwlDefaultChannels5G));
        Adapter->Channels5GCount = sizeof(IwlDefaultChannels5G);
    }
    DPRINT1("IWLBE: %lu 2.4 GHz and %lu 5 GHz channels allowed\n", Adapter->Channels2GCount, Adapter->Channels5GCount);
}

static
NTSTATUS
IwlConfigureFirmware(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR Buffer[IWL_SCAN_CONFIG_SIZE], Mcc[IWL_MCC_CMD_SIZE];
    PUCHAR Response;
    ULONG Returned = 0, Header;
    NTSTATUS Status;

    IwlPutLe32(Buffer, Adapter->ValidTxChains);
    Status = IwlSendCommand(Adapter, IWL_GRP_LEGACY, IWL_CMD_TX_ANT_CONFIGURATION, Buffer, 4, NULL, 0, NULL);
    if (!NT_SUCCESS(Status))
        return Status;

    IwlPutLe32(Buffer, IWL_BT_COEX_NW);
    IwlPutLe32(Buffer + 4, IWL_BT_COEX_MODULES);
    Status = IwlSendCommand(Adapter, IWL_GRP_LEGACY, IWL_CMD_BT_CONFIG, Buffer, 8, NULL, 0, NULL);
    if (!NT_SUCCESS(Status))
        return Status;

    IwlPutLe32(Buffer, IWL_SOC_CONFIG_DISCRETE | IWL_SOC_CONFIG_LOW_LATENCY);
    IwlPutLe32(Buffer + 4, IWL_SOC_LATENCY_US);
    Status = IwlSendCommand(Adapter, IWL_GRP_SYSTEM, IWL_CMD_SOC_CONFIGURATION, Buffer, 8, NULL, 0, NULL);
    if (!NT_SUCCESS(Status))
        return Status;

    /* the reference's order after the soc configuration (mvm/fw.c iwl_mvm_up): the device power
     * command, the regulatory update, and only then the scan configuration */
    RtlZeroMemory(Buffer, sizeof(Buffer));
    Status = IwlSendCommand(Adapter, IWL_GRP_LEGACY, IWL_CMD_POWER_TABLE, Buffer, IWL_POWER_CMD_SIZE, NULL, 0, NULL);
    if (!NT_SUCCESS(Status))
        return Status;

    Response = IwlAllocate(IWL_RESP_MAX);
    if (!Response)
        return STATUS_INSUFFICIENT_RESOURCES;

    RtlZeroMemory(Mcc, sizeof(Mcc));
    IwlPutLe16(Mcc, IWL_MCC_WORLD);
    Header = IwlMccRespHeader(&Adapter->Fw);
    Status = IwlSendCommand(Adapter, IWL_GRP_LEGACY, IWL_CMD_MCC_UPDATE, Mcc, sizeof(Mcc),
                            Response, IWL_RESP_MAX, &Returned);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: regulatory update failed 0x%08lx, using default channels\n", Status);
        Returned = 0;
    }
    IwlUpdateChannels(Adapter, Response, Returned, Header);
    IwlFree(Response);
    if (Adapter->FirmwareDead)
        return STATUS_DEVICE_HARDWARE_ERROR;

    RtlZeroMemory(Buffer, sizeof(Buffer));
    IwlPutLe32(Buffer + 4, Adapter->ValidTxChains);
    IwlPutLe32(Buffer + 8, Adapter->ValidRxChains);
    return IwlSendCommand(Adapter, IWL_GRP_LONG, IWL_CMD_SCAN_CFG, Buffer, IWL_SCAN_CONFIG_SIZE, NULL, 0, NULL);
}

/* The notification versions the driver parses with, against the versions the image declares: one
 * line per difference (TX_CMD is sent from the transmit queues, not IwlSendCommand, so its command
 * version is checked here too). Groups as the image declares them: its legacy notifications under
 * IWL_GRP_LEGACY, the MCC and TX responses under IWL_GRP_LONG. */
static const struct
{
    UCHAR Group;
    UCHAR Command;
    UCHAR Notification;
    UCHAR Version;
    PCSTR Name;
} IwlNotificationVersions[] =
{
    { IWL_GRP_LEGACY, IWL_CMD_TX, FALSE, 12, "TX_CMD" },
    { IWL_GRP_LEGACY, IWL_CMD_TX, TRUE, 9, "TX_CMD response" },
    { IWL_GRP_LEGACY, IWL_CMD_ALIVE, TRUE, 8, "UCODE_ALIVE_NTFY" },
    { IWL_GRP_LEGACY, IWL_CMD_SCAN_COMPLETE_UMAC, TRUE, 1, "SCAN_COMPLETE_UMAC" },
    { IWL_GRP_LEGACY, IWL_CMD_SCAN_ITERATION_COMPLETE, TRUE, 3, "SCAN_ITERATION_COMPLETE_UMAC" },
    { IWL_GRP_LEGACY, IWL_CMD_RX_MPDU, TRUE, 10, "REPLY_RX_MPDU_CMD" },
    { IWL_GRP_LONG, IWL_CMD_MCC_UPDATE, TRUE, 10, "MCC_UPDATE response" },
    { IWL_GRP_MAC_CONF, IWL_CMD_MISSED_BEACONS, TRUE, 5, "MISSED_BEACONS_NOTIF" },
    { IWL_GRP_MAC_CONF, IWL_CMD_SESSION_PROTECTION_NOTIF, TRUE, 3, "SESSION_PROTECTION_NOTIF" },
    { IWL_GRP_REGULATORY, IWL_CMD_PNVM_INIT_COMPLETE, TRUE, 1, "PNVM_INIT_COMPLETE_NTFY" },
    { IWL_GRP_LONG, IWL_CMD_TXPATH_FLUSH, TRUE, 1, "TXPATH_FLUSH response" },
};

static
VOID
IwlLogFirmwareVersions(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;
    UCHAR Declared;

    for (i = 0; i < RTL_NUMBER_OF(IwlNotificationVersions); i++)
    {
        Declared = IwlNotificationVersions[i].Notification ?
            IwlFirmwareNotifVer(&Adapter->Fw, IwlNotificationVersions[i].Group, IwlNotificationVersions[i].Command) :
            IwlFirmwareCmdVer(&Adapter->Fw, IwlNotificationVersions[i].Group, IwlNotificationVersions[i].Command);
        if (Declared != IWL_FW_CMD_VER_UNKNOWN && Declared != IwlNotificationVersions[i].Version)
            DPRINT1("IWLBE: %s declared version %u, the driver's structure is version %u\n",
                    IwlNotificationVersions[i].Name, Declared, IwlNotificationVersions[i].Version);
    }
    DPRINT1("IWLBE: %lu command versions declared by the image\n", Adapter->Fw.CmdVersionCount);
}

NTSTATUS
IwlBootFirmware(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;

    IwlLogFirmwareVersions(Adapter);
    Status = IwlWaitAlive(Adapter);
    if (NT_SUCCESS(Status))
        Status = IwlBootFirmwareKicked(Adapter);

    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: firmware bring-up failed 0x%08lx\n", Status);
        return Status;
    }

    DPRINT1("IWLBE: firmware running\n");
    return STATUS_SUCCESS;
}

/* The boot after ALIVE (IwlBootFirmware, or the restart of mlme.c IwlRestartFirmware): the PNVM, the
 * init sequence, the configuration commands and the interface's contexts */
NTSTATUS
IwlBootFirmwareKicked(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;

    Status = IwlLoadPnvm(Adapter);
    if (NT_SUCCESS(Status))
        Status = IwlRunInitSequence(Adapter);
    if (NT_SUCCESS(Status))
        Status = IwlConfigureFirmware(Adapter);
    if (NT_SUCCESS(Status))
        Status = IwlVifInit(Adapter);

    if (!NT_SUCCESS(Status))
    {
        DPRINT1("IWLBE: firmware bring-up failed 0x%08lx\n", Status);
        return Status;
    }

    DPRINT1("IWLBE: firmware running\n");
    return STATUS_SUCCESS;
}
