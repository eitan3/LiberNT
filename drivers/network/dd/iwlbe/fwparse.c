/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Firmware image and PNVM parsing
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#include <ntddk.h>
#include "iwlhw.h"
#include "iwlfw.h"

static
ULONG
IwlReadLe32(
    _In_reads_bytes_(4) const UCHAR *Data)
{
    return Data[0] | ((ULONG)Data[1] << 8) | ((ULONG)Data[2] << 16) | ((ULONG)Data[3] << 24);
}

/* An error-table region of the image (TLV IWL_TLV_TYPE_REGIONS of iwlhw.h): the reference's reader of
 * the assert tables (iwl-drv.c iwl_parse_dbg_tlv_assert_tables:732-786) — the region at the TLV's
 * data, special device memory only, the address base_addr + offset without the cache-control bits;
 * the TCM and RCM tables are kept here, the UMAC and LMAC ones come from ALIVE */
static
VOID
IwlParseErrorRegion(
    _Inout_ PIWL_FIRMWARE Fw,
    _In_reads_bytes_(Length) const UCHAR *Data,
    _In_ ULONG Length)
{
    ULONG Address;

    if (Length < IWL_REGION_SPECIAL_MEM_END || Data[IWL_REGION_TYPE] != IWL_REGION_SPECIAL_DEVICE_MEMORY)
        return;
    Address = (IwlReadLe32(Data + IWL_REGION_SPECIAL_BASE) + IwlReadLe32(Data + IWL_REGION_SPECIAL_OFFSET)) &
              ~IWL_FW_ADDR_CACHE_CONTROL;
    switch (Data[IWL_REGION_SUB_TYPE])
    {
        case IWL_REGION_SUB_TCM1_ERROR_TABLE:
            Fw->TcmErrorTable[0] = Address;
            break;
        case IWL_REGION_SUB_TCM2_ERROR_TABLE:
            Fw->TcmErrorTable[1] = Address;
            break;
        case IWL_REGION_SUB_RCM1_ERROR_TABLE:
            Fw->RcmErrorTable[0] = Address;
            break;
        case IWL_REGION_SUB_RCM2_ERROR_TABLE:
            Fw->RcmErrorTable[1] = Address;
            break;
        default:
            break;
    }
}

NTSTATUS
IwlParseFirmware(
    _Inout_ PIWL_FIRMWARE Fw)
{
    const UCHAR *Data = Fw->File;
    ULONG Offset = IWL_UCODE_TLV_START, Type, Length, Index;
    PIWL_CMD_VERSION Entry;

    if (!Data || Fw->FileLength < IWL_UCODE_TLV_START ||
        IwlReadLe32(Data) != 0 || IwlReadLe32(Data + 4) != IWL_UCODE_MAGIC)
        return STATUS_INVALID_IMAGE_FORMAT;

    Fw->Version = IwlReadLe32(Data + 72);
    Fw->SectionCount = 0;
    Fw->Iml = NULL;
    Fw->Pnvm = NULL;
    Fw->PcCount = 0;
    Fw->CmdVersionCount = 0;
    Fw->TcmErrorTable[0] = 0;
    Fw->TcmErrorTable[1] = 0;
    Fw->RcmErrorTable[0] = 0;
    Fw->RcmErrorTable[1] = 0;

    while (Fw->FileLength - Offset >= 8)
    {
        Type = IwlReadLe32(Data + Offset);
        Length = IwlReadLe32(Data + Offset + 4);
        Offset += 8;
        if (Length > Fw->FileLength - Offset)
            return STATUS_INVALID_IMAGE_FORMAT;

        switch (Type)
        {
            case IWL_TLV_SEC_RT:
                if (Length < 4)
                    break;
                if (Fw->SectionCount >= RTL_NUMBER_OF(Fw->Sections))
                    return STATUS_INVALID_IMAGE_FORMAT;
                Fw->Sections[Fw->SectionCount].Offset = IwlReadLe32(Data + Offset);
                Fw->Sections[Fw->SectionCount].Data = Data + Offset + 4;
                Fw->Sections[Fw->SectionCount].Length = Length - 4;
                Fw->SectionCount++;
                break;

            case IWL_TLV_IML:
                Fw->Iml = Data + Offset;
                Fw->ImlLength = Length;
                break;

            case IWL_TLV_PNVM_DATA:
                Fw->Pnvm = Data + Offset;
                Fw->PnvmLength = Length;
                break;

            case IWL_TLV_PHY_SKU:
                if (Length >= 4)
                    Fw->PhyConfig = IwlReadLe32(Data + Offset);
                break;

            case IWL_TLV_DEF_CALIB:
                if (Length >= 12 && IwlReadLe32(Data + Offset) == 0)
                {
                    Fw->CalibFlow = IwlReadLe32(Data + Offset + 4);
                    Fw->CalibEvent = IwlReadLe32(Data + Offset + 8);
                }
                break;

            case IWL_TLV_ENABLED_CAPABILITIES:
                if (Length >= 8)
                {
                    Index = IwlReadLe32(Data + Offset);
                    if (Index < RTL_NUMBER_OF(Fw->Capabilities))
                        Fw->Capabilities[Index] = IwlReadLe32(Data + Offset + 4);
                }
                break;

            case IWL_TLV_CURRENT_PC:
                /* whole entries only: a trailing partial entry is not a register */
                for (Index = 0;
                     Index + IWL_PC_ENTRY_SIZE <= Length && Fw->PcCount < IWL_PC_MAX;
                     Index += IWL_PC_ENTRY_SIZE)
                {
                    Fw->Pc[Fw->PcCount].Name = Data + Offset + Index;
                    Fw->Pc[Fw->PcCount].Address = IwlReadLe32(Data + Offset + Index + IWL_PC_NAME_LENGTH);
                    Fw->PcCount++;
                }
                break;

            case IWL_TLV_CMD_VERSIONS:
                /* whole entries only: a trailing partial entry is not a declaration */
                for (Index = 0;
                     Index + IWL_FW_CMD_VERSION_ENTRY_SIZE <= Length && Fw->CmdVersionCount < IWL_FW_CMD_VERSION_MAX;
                     Index += IWL_FW_CMD_VERSION_ENTRY_SIZE)
                {
                    Entry = &Fw->CmdVersions[Fw->CmdVersionCount++];
                    Entry->Command = Data[Offset + Index];
                    Entry->Group = Data[Offset + Index + 1];
                    Entry->CommandVersion = Data[Offset + Index + 2];
                    Entry->NotificationVersion = Data[Offset + Index + 3];
                }
                break;

            case IWL_TLV_TYPE_REGIONS:
                IwlParseErrorRegion(Fw, Data + Offset, Length);
                break;

            default:
                break;
        }

        Offset += (Length + 3) & ~3UL;
        if (Offset > Fw->FileLength)
            break;
    }

    if (!Fw->SectionCount || !Fw->Iml)
        return STATUS_INVALID_IMAGE_FORMAT;
    return STATUS_SUCCESS;
}

static
const IWL_CMD_VERSION *
IwlFindCmdVersion(
    _In_ const IWL_FIRMWARE *Fw,
    _In_ UCHAR Group,
    _In_ UCHAR Command)
{
    ULONG i;

    for (i = 0; i < Fw->CmdVersionCount; i++)
    {
        if (Fw->CmdVersions[i].Group == Group && Fw->CmdVersions[i].Command == Command)
            return &Fw->CmdVersions[i];
    }
    return NULL;
}

UCHAR
IwlFirmwareCmdVer(
    _In_ const IWL_FIRMWARE *Fw,
    _In_ UCHAR Group,
    _In_ UCHAR Command)
{
    const IWL_CMD_VERSION *Entry;

    /* a legacy command is sent and declared under group 1 (fw/img.c:44); a declared 99 is the
     * reference's "not declared" and reads the same here */
    Entry = IwlFindCmdVersion(Fw, Group ? Group : IWL_GRP_LONG, Command);
    return Entry ? Entry->CommandVersion : IWL_FW_CMD_VER_UNKNOWN;
}

UCHAR
IwlFirmwareNotifVer(
    _In_ const IWL_FIRMWARE *Fw,
    _In_ UCHAR Group,
    _In_ UCHAR Command)
{
    const IWL_CMD_VERSION *Entry = IwlFindCmdVersion(Fw, Group, Command);

    return Entry ? Entry->NotificationVersion : IWL_FW_CMD_VER_UNKNOWN;
}

ULONG
IwlMccRespHeader(
    _In_ const IWL_FIRMWARE *Fw)
{
    UCHAR Version = IwlFirmwareNotifVer(Fw, IWL_GRP_LONG, IWL_CMD_MCC_UPDATE);

    /* mvm/nvm.c iwl_mvm_update_mcc: the v8 header from notification version 8 (an undeclared
     * version is the reference's default 0, not a version), else the v4 one when the image
     * declares the 11ax capability, else the v3 one */
    if (Version != IWL_FW_CMD_VER_UNKNOWN && Version >= 8)
        return IWL_MCC_RESP_HEADER_V8;
    if (Fw->Capabilities[IWL_FW_CAPA_MCC_11AX / 32] & IWL_BIT(IWL_FW_CAPA_MCC_11AX % 32))
        return IWL_MCC_RESP_HEADER_V4;
    return IWL_MCC_RESP_HEADER_V3;
}

static
ULONG
IwlParsePnvmSection(
    _In_reads_bytes_(Length) const UCHAR *Data,
    _In_ ULONG Length,
    _In_ ULONG MacType,
    _In_ ULONG RfType,
    _Out_writes_(IWL_PNVM_MAX_CHUNKS) PIWL_SECTION Chunks)
{
    ULONG Offset = 0, Type, TlvLength, Count = 0, Size;
    BOOLEAN Match = FALSE;

    while (Length - Offset >= 8)
    {
        Type = IwlReadLe32(Data + Offset);
        TlvLength = IwlReadLe32(Data + Offset + 4);
        Offset += 8;
        if (TlvLength > Length - Offset)
            return 0;

        if (Type == IWL_TLV_PNVM_SKU)
            break;

        switch (Type)
        {
            case IWL_TLV_HW_TYPE:
                if (TlvLength >= 4 && !Match &&
                    (IwlReadLe32(Data + Offset) & 0xFFFF) == MacType &&
                    (IwlReadLe32(Data + Offset) >> 16) == RfType)
                {
                    Match = TRUE;
                }
                break;

            case IWL_TLV_SEC_RT:
                if (TlvLength < 4 || IwlReadLe32(Data + Offset) == IWL_PNVM_SKIP_SECTION)
                    break;
                if (Count >= IWL_PNVM_MAX_CHUNKS)
                    return 0;
                Chunks[Count].Offset = IwlReadLe32(Data + Offset);
                Chunks[Count].Data = Data + Offset + 4;
                Chunks[Count].Length = TlvLength - 4;
                Count++;
                break;

            case IWL_TLV_MEM_DESC:
                if (TlvLength < 8)
                    return 0;
                Size = IwlReadLe32(Data + Offset + 4);
                if (Size != TlvLength - 8)
                    return 0;
                if (Count >= IWL_PNVM_MAX_CHUNKS)
                    return 0;
                Chunks[Count].Offset = IwlReadLe32(Data + Offset);
                Chunks[Count].Data = Data + Offset + 8;
                Chunks[Count].Length = Size;
                Count++;
                break;

            default:
                break;
        }

        Offset += (TlvLength + 3) & ~3UL;
        if (Offset > Length)
            break;
    }

    return Match ? Count : 0;
}

ULONG
IwlParsePnvm(
    _In_reads_bytes_(Length) const UCHAR *Data,
    _In_ ULONG Length,
    _In_reads_(3) const ULONG *SkuId,
    _In_ ULONG MacType,
    _In_ ULONG RfType,
    _Out_writes_(IWL_PNVM_MAX_CHUNKS) PIWL_SECTION Chunks)
{
    ULONG Offset = 0, Type, TlvLength, Count;

    while (Data && Length - Offset >= 8)
    {
        Type = IwlReadLe32(Data + Offset);
        TlvLength = IwlReadLe32(Data + Offset + 4);
        Offset += 8;
        if (TlvLength > Length - Offset)
            return 0;

        if (Type == IWL_TLV_PNVM_SKU && TlvLength >= 12 &&
            IwlReadLe32(Data + Offset) == SkuId[0] &&
            IwlReadLe32(Data + Offset + 4) == SkuId[1] &&
            IwlReadLe32(Data + Offset + 8) == SkuId[2])
        {
            Offset += (TlvLength + 3) & ~3UL;
            if (Offset > Length)
                return 0;
            Count = IwlParsePnvmSection(Data + Offset, Length - Offset, MacType, RfType, Chunks);
            if (Count)
                return Count;
            continue;
        }

        Offset += (TlvLength + 3) & ~3UL;
        if (Offset > Length)
            break;
    }

    return 0;
}
