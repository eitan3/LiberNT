/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     PCIe transport: registers, DMA rings, host commands and interrupts
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#include "iwlbe.h"
#include "iwlboot.h"
#include "iwlict.h"
#include "iwlmsix.h"

#define NDEBUG
#include <debug.h>

#define IWL_WORKER_POLL_MS              10

BOOLEAN
IwlAllocDma(
    _In_ PIWL_ADAPTER Adapter,
    _Out_ PIWL_DMA Dma,
    _In_ ULONG Length,
    _In_ BOOLEAN Cached)
{
    RtlZeroMemory(Dma, sizeof(*Dma));
    NdisMAllocateSharedMemory(Adapter->MiniportAdapterHandle, Length, Cached, &Dma->Va, &Dma->Pa);
    if (!Dma->Va)
        return FALSE;

    Dma->Length = Length;
    Dma->Cached = Cached;
    RtlZeroMemory(Dma->Va, Length);
    return TRUE;
}

VOID
IwlFreeDma(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_DMA Dma)
{
    if (Dma->Va)
        NdisMFreeSharedMemory(Adapter->MiniportAdapterHandle, Dma->Length, Dma->Cached, Dma->Va, Dma->Pa);
    RtlZeroMemory(Dma, sizeof(*Dma));
}

static
NDIS_STATUS
IwlRegisterDma(
    _In_ PIWL_ADAPTER Adapter)
{
    NDIS_SG_DMA_DESCRIPTION Description;

    NdisZeroMemory(&Description, sizeof(Description));
    Description.Header.Type = NDIS_OBJECT_TYPE_SG_DMA_DESCRIPTION;
    Description.Header.Revision = NDIS_SG_DMA_DESCRIPTION_REVISION_1;
    Description.Header.Size = NDIS_SIZEOF_SG_DMA_DESCRIPTION_REVISION_1;
    Description.Flags = NDIS_SG_DMA_64_BIT_ADDRESS;
    Description.MaximumPhysicalMapping = 64 * 1024;

    return NdisMRegisterScatterGatherDma(Adapter->MiniportAdapterHandle, &Description, &Adapter->DmaHandle);
}

NDIS_STATUS
IwlMapResources(
    _In_ PIWL_ADAPTER Adapter,
    _In_opt_ PNDIS_RESOURCE_LIST Resources)
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Descriptor;
    USHORT VendorId = 0, Command = 0;
    NDIS_STATUS Status;
    ULONG i;

    if (!Resources)
        return NDIS_STATUS_RESOURCES;

    for (i = 0; i < Resources->Count; i++)
    {
        Descriptor = &Resources->PartialDescriptors[i];
        if ((Descriptor->Type == CmResourceTypeMemory || Descriptor->Type == CmResourceTypeMemoryLarge) &&
            !Adapter->RegisterLength)
        {
            Adapter->RegisterPhysical = Descriptor->u.Memory.Start;
            Adapter->RegisterLength = min(Descriptor->u.Memory.Length, 0x4000);
            if (Descriptor->Type == CmResourceTypeMemoryLarge && !Adapter->RegisterLength)
                Adapter->RegisterLength = 0x4000;
        }
        else if (Descriptor->Type == CmResourceTypeInterrupt)
        {
            Adapter->HasInterrupt = TRUE;
        }
    }

    if (Adapter->RegisterLength < 0x1000)
    {
        DPRINT1("IWLBE: no register window (length %lu)\n", Adapter->RegisterLength);
        return NDIS_STATUS_RESOURCES;
    }

    if (NdisMGetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG,
                        FIELD_OFFSET(PCI_COMMON_CONFIG, VendorID), &VendorId, sizeof(VendorId)) != sizeof(VendorId) ||
        NdisMGetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG,
                        FIELD_OFFSET(PCI_COMMON_CONFIG, Command), &Command, sizeof(Command)) != sizeof(Command) ||
        VendorId != 0x8086)
    {
        DPRINT1("IWLBE: unexpected PCI function (vendor %04x)\n", VendorId);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    if ((Command & (PCI_ENABLE_MEMORY_SPACE | PCI_ENABLE_BUS_MASTER)) != (PCI_ENABLE_MEMORY_SPACE | PCI_ENABLE_BUS_MASTER))
    {
        Command |= PCI_ENABLE_MEMORY_SPACE | PCI_ENABLE_BUS_MASTER;
        NdisMSetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG,
                        FIELD_OFFSET(PCI_COMMON_CONFIG, Command), &Command, sizeof(Command));
    }

    Status = NdisMMapIoSpace((PVOID *)&Adapter->Registers, Adapter->MiniportAdapterHandle,
                             Adapter->RegisterPhysical, Adapter->RegisterLength);
    if (Status != NDIS_STATUS_SUCCESS)
    {
        DPRINT1("IWLBE: NdisMMapIoSpace failed 0x%08lx\n", Status);
        Adapter->Registers = NULL;
        return Status;
    }

    Status = IwlRegisterDma(Adapter);
    if (Status != NDIS_STATUS_SUCCESS)
    {
        DPRINT1("IWLBE: DMA registration failed 0x%08lx\n", Status);
        return Status;
    }

    Adapter->HwRev = IwlRead32(Adapter, CSR_HW_REV);
    Adapter->HwRfId = IwlRead32(Adapter, CSR_HW_RF_ID);
    DPRINT1("IWLBE: hw_rev 0x%08lx (mac type 0x%03lx step %lu) rf_id 0x%08lx (type 0x%03lx)\n",
            Adapter->HwRev, CSR_HW_REV_TYPE(Adapter->HwRev), CSR_HW_REV_STEP(Adapter->HwRev),
            Adapter->HwRfId, CSR_HW_RFID_TYPE(Adapter->HwRfId));
    if (Adapter->HwRev == 0xFFFFFFFF)
        return NDIS_STATUS_ADAPTER_NOT_FOUND;

    return NDIS_STATUS_SUCCESS;
}

VOID
IwlUnmapResources(
    _In_ PIWL_ADAPTER Adapter)
{
    if (Adapter->DmaHandle)
    {
        NdisMDeregisterScatterGatherDma(Adapter->DmaHandle);
        Adapter->DmaHandle = NULL;
    }
    if (Adapter->Registers)
    {
        NdisMUnmapIoSpace(Adapter->MiniportAdapterHandle, Adapter->Registers, Adapter->RegisterLength);
        Adapter->Registers = NULL;
    }
}

static
BOOLEAN
IwlPoll(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Offset,
    _In_ ULONG Mask,
    _In_ ULONG Value,
    _In_ ULONG TimeoutUs)
{
    ULONG Waited;

    for (Waited = 0; Waited <= TimeoutUs; Waited += 10)
    {
        if ((IwlRead32(Adapter, Offset) & Mask) == Value)
            return TRUE;
        KeStallExecutionProcessor(10);
    }
    return FALSE;
}

static
BOOLEAN
IwlGrabNicAccess(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlSetBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_MAC_ACCESS_REQ);
    KeStallExecutionProcessor(2);
    if (IwlPoll(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_MAC_STATUS, CSR_GP_CNTRL_MAC_STATUS, 15000))
        return TRUE;

    IwlClearBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_MAC_ACCESS_REQ);
    DPRINT1("IWLBE: NIC access timed out, GP_CNTRL 0x%08lx\n", IwlRead32(Adapter, CSR_GP_CNTRL));
    return FALSE;
}

static
VOID
IwlReleaseNicAccess(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlClearBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_MAC_ACCESS_REQ);
}

VOID
IwlWritePrph(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Address,
    _In_ ULONG Value)
{
    if (IwlGrabNicAccess(Adapter))
    {
        IwlWrite32(Adapter, HBUS_TARG_PRPH_WADDR, (Address & 0xFFFFFF) | (3UL << 24));
        IwlWrite32(Adapter, HBUS_TARG_PRPH_WDAT, Value);
        IwlReleaseNicAccess(Adapter);
    }
}

static
VOID
IwlDisableInterrupts(
    _In_ PIWL_ADAPTER Adapter)
{
    if (Adapter->MsixEnabled)
    {
        /* the two mask registers with every cause set: in MSI-X a cause is disabled when its bit
         * stands in them (pcie/internal.h:900-906 writes the init sets, which are the enabled
         * causes), and nothing is acknowledged there, as in that disable */
        IwlWrite32(Adapter, CSR_MSIX_FH_INT_MASK_AD, 0xFFFFFFFF);
        IwlWrite32(Adapter, CSR_MSIX_HW_INT_MASK_AD, 0xFFFFFFFF);
        return;
    }
    IwlWrite32(Adapter, CSR_INT_MASK, 0);
    IwlWrite32(Adapter, CSR_INT, 0xFFFFFFFF);
    IwlWrite32(Adapter, CSR_FH_INT_STATUS, 0xFFFFFFFF);
}

static
VOID
IwlEnableInterrupts(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Mask)
{
    unsigned int Hw, Fh;

    Adapter->IntMask = Mask;
    if (!Adapter->MsixEnabled)
    {
        IwlWrite32(Adapter, CSR_INT_MASK, Mask);
        return;
    }
    /* the enabled sets of the phase in the two registers' own layout (iwlmsix.h
     * IwlMsixEnabledSets), written inverted: a cause is enabled when its bit is unset there */
    IwlMsixEnabledSets(Mask, &Hw, &Fh);
    IwlWrite32(Adapter, CSR_MSIX_FH_INT_MASK_AD, ~Fh);
    IwlWrite32(Adapter, CSR_MSIX_HW_INT_MASK_AD, ~Hw);
}

/* The interrupt-cause table in DRAM, as the reference's MSI path uses it (pcie/rx.c
 * iwl_pcie_reset_ict:2213-2240): zeroed, told to the device through CSR_DRAM_INT_TBL_REG (the
 * address above bit 12 with ENABLE, WRAP_CHECK and WRITE_POINTER, iwlict.h IwlIctRegister), the
 * pending causes cleared and the reader's index at 0.  Written before the firmware boots
 * (_iwl_trans_pcie_start_hw, pcie/trans.c:1382) and at the ALIVE cause (trans-gen2.c:381), before
 * the receive ring's pointer.  Without a table in the device's address range CSR_INT alone carries
 * the causes, as before */
static
VOID
IwlIctReset(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONGLONG Pa;
    ULONG Reg;

    if (!Adapter->IctTable.Va)
        return;
    NdisAcquireSpinLock(&Adapter->IctLock);
    Adapter->IctEnabled = FALSE;
    RtlZeroMemory(Adapter->IctTable.Va, Adapter->IctTable.Length);
    Pa = IwlDmaAddress(&Adapter->IctTable);
    Reg = IwlIctRegister(Pa);
    IwlWrite32(Adapter, CSR_DRAM_INT_TBL_REG, Reg);
    IwlWrite32(Adapter, CSR_INT, 0xFFFFFFFF);
    Adapter->IctIndex = 0;
    Adapter->IctEnabled = TRUE;
    NdisReleaseSpinLock(&Adapter->IctLock);
    DPRINT1("IWLBE: ict: table pa 0x%016llx reg 0x%08lx\n", Pa, Reg);
}

/* iwl_pcie_disable_ict (pcie/rx.c:2243-2250) drops the table from use on the way down; the
 * register is cleared as well, before the device is reset (IwlStopDevice) */
static
VOID
IwlIctDisable(
    _In_ PIWL_ADAPTER Adapter)
{
    NdisAcquireSpinLock(&Adapter->IctLock);
    Adapter->IctEnabled = FALSE;
    NdisReleaseSpinLock(&Adapter->IctLock);
    if (Adapter->IctTable.Va)
        IwlWrite32(Adapter, CSR_DRAM_INT_TBL_REG, 0);
}

/* The table's causes drained by the worker, which keeps reading CSR_INT beside it (iwlict.h
 * IwlIctCause): nothing while the table is not in use; the lock keeps one index between the
 * worker and the reset/disable paths, which run below device level.  The service routine reads
 * the table without draining it (IwlIctPeek) */
static
ULONG
IwlIctRead(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG Cause = 0;
    unsigned int Index;

    if (!Adapter->IctEnabled)
        return 0;
    NdisAcquireSpinLock(&Adapter->IctLock);
    if (Adapter->IctEnabled)
    {
        Index = Adapter->IctIndex;
        Cause = IwlIctCause(Adapter->IctTable.Va, &Index);
        Adapter->IctIndex = Index;
    }
    NdisReleaseSpinLock(&Adapter->IctLock);
    return Cause;
}

/* The table's causes for the service routine, which runs at device level: no lock and no drain.
 * The entries are read from the worker's index up to the first zero and OR-ed as they are; the
 * worker drains them later (IwlIctRead) and may see the same bits a second time, which is harmless
 * for cause bits.  An NDIS spin lock is not taken at device level (it raises to dispatch level),
 * and nothing is printed there */
static
ULONG
IwlIctPeek(
    _In_ PIWL_ADAPTER Adapter)
{
    unsigned int Index;

    if (!Adapter->IctEnabled)
        return 0;
    Index = Adapter->IctIndex;
    return IwlIctCause(Adapter->IctTable.Va, &Index);
}

static
BOOLEAN
IwlSetHwReady(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlSetBits(Adapter, CSR_HW_IF_CONFIG, CSR_HW_IF_CONFIG_NIC_READY);
    if (!IwlPoll(Adapter, CSR_HW_IF_CONFIG, CSR_HW_IF_CONFIG_NIC_READY, CSR_HW_IF_CONFIG_NIC_READY, 50))
        return FALSE;

    IwlSetBits(Adapter, CSR_MBOX_SET, CSR_MBOX_SET_OS_ALIVE);
    return TRUE;
}

static
NTSTATUS
IwlPrepareCardHw(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG Attempt, Waited;

    if (IwlSetHwReady(Adapter))
        return STATUS_SUCCESS;

    /* The reference's waits (pcie/trans.c iwl_pcie_prepare_card_hw): a sleep after the link
     * power-down bit (usleep_range(1000, 2000), a thread sleep), then per attempt 150 ms of
     * 200 us sleeps between the ready polls (usleep_range(200, 1000), t += 200 while t < 150000,
     * a sub-millisecond wait: stalling, as a thread sleep of 200 us is one clock tick here),
     * then msleep(25). The bounds are the reference's, including the worst case. */
    IwlSetBits(Adapter, CSR_DBG_LINK_PWR_MGMT, CSR_DBG_LINK_PWR_MGMT_DISCON);
    IwlSleep(1);

    for (Attempt = 0; Attempt < 10; Attempt++)
    {
        IwlSetBits(Adapter, CSR_HW_IF_CONFIG, CSR_HW_IF_CONFIG_PREPARE);
        for (Waited = 0; Waited < 150000; Waited += 200)
        {
            if (IwlSetHwReady(Adapter))
                return STATUS_SUCCESS;
            KeStallExecutionProcessor(200);
        }
        IwlSleep(25);
    }

    DPRINT1("IWLBE: the card did not become ready, HW_IF_CONFIG 0x%08lx\n", IwlRead32(Adapter, CSR_HW_IF_CONFIG));
    return STATUS_IO_DEVICE_ERROR;
}

static
VOID
IwlSoftwareReset(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlSetBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_SW_RESET);
    IwlSleep(15);
}

static
VOID
IwlAdapterBus(
    _Out_ PIWL_BUS Bus,
    _In_ PIWL_ADAPTER Adapter);

/* The MSI-X tables before the firmware boots, as iwl_pcie_conf_msix_hw writes them for one vector
 * (pcie/trans.c:1137-1166): UREG_CHICK's MSI-X bit (the peripheral is reachable here, the MAC clock
 * started: the reference has STATUS_DEVICE_ENABLED set by apm_init, trans.c:317, before init_msix at
 * 1831), receive queue 0 mapped to vector 0 with the no-auto-clear nibble since the vector serves
 * the other causes too (iwl_pcie_map_rx_causes:1110-1135), every non-receive cause the same way
 * (iwl_pcie_map_non_rx_causes:1089-1105), each cause's mask bit cleared as it is mapped, a cause
 * being enabled when its bit is unset (pcie/internal.h:972-974), and the enabled sets read back
 * from the mask registers (1168-1182).  The receive queue's table entry is the only one this driver
 * has: its single queue.  The interrupt-cause table is not used in MSI-X mode (the reference
 * allocates it on the MSI branch only, trans.c:3918-3924) */
static
VOID
IwlMsixConfigure(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;

    IwlWritePrph(Adapter, UREG_CHICK + IWL_UMAC_PRPH_OFFSET, UREG_CHICK_MSIX_ENABLE);
    IwlWrite32(Adapter, CSR_MSIX_FH_INT_MASK_AD, ~(unsigned int)MSIX_FH_INT_CAUSES_Q(0));
    IwlWrite8(Adapter, CSR_MSIX_RX_IVAR(0), IwlMsixIvarValue(0));
    for (i = 0; i < IWL_MSIX_NON_RX_COUNT; i++)
    {
        IwlWrite8(Adapter,
                  CSR_MSIX_IVAR(IwlMsixIvarAddress(IwlMsixNonRxCauses[i].Register, IwlMsixNonRxCauses[i].Bit)),
                  IwlMsixIvarValue(0));
        IwlClearBits(Adapter, IwlMsixNonRxCauses[i].Register, IwlMsixNonRxCauses[i].Bit);
    }
    Adapter->MsixFhInit = ~IwlRead32(Adapter, CSR_MSIX_FH_INT_MASK_AD);
    Adapter->MsixHwInit = ~IwlRead32(Adapter, CSR_MSIX_HW_INT_MASK_AD);
    DPRINT1("IWLBE: msix ivar: vector 0: rx0 0x%02x, %lu non-rx causes 0x%02x, enabled fh 0x%08lx hw 0x%08lx\n",
            (ULONG)IwlMsixIvarValue(0), (ULONG)IWL_MSIX_NON_RX_COUNT, (ULONG)IwlMsixIvarValue(0),
            Adapter->MsixFhInit, Adapter->MsixHwInit);
}

static
NTSTATUS
IwlApmInit(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlSetBits(Adapter, CSR_GIO_CHICKEN_BITS, CSR_GIO_CHICKEN_DIS_L0S_TIMER);
    IwlSetBits(Adapter, CSR_DBG_HPET_MEM, CSR_DBG_HPET_MEM_VALUE);
    IwlSetBits(Adapter, CSR_HW_IF_CONFIG, CSR_HW_IF_CONFIG_HAP_WAKE);
    IwlSetBits(Adapter, CSR_GIO, CSR_GIO_L0S_DISABLED);

    IwlSetBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_MAC_ACCESS_REQ | CSR_GP_CNTRL_BZ_MAC_INIT);
    if (!IwlPoll(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_MAC_STATUS, CSR_GP_CNTRL_MAC_STATUS, 25000))
    {
        DPRINT1("IWLBE: MAC clock did not start, GP_CNTRL 0x%08lx\n", IwlRead32(Adapter, CSR_GP_CNTRL));
        return STATUS_IO_TIMEOUT;
    }

    /* the interrupt mode the bus left: MSI-X's bit and tables (IwlMsixConfigure), or the MSI bit
     * (pcie/trans.c:1144-1145) with the interrupt-cause table below */
    if (Adapter->MsixEnabled)
        IwlMsixConfigure(Adapter);
    else
        IwlWritePrph(Adapter, UREG_CHICK + IWL_UMAC_PRPH_OFFSET, UREG_CHICK_MSI_ENABLE);
    /* the interrupt-mode bit read back right after the write, with the kick still ahead: at the umac
     * address the write went to and at the raw address without the offset (0xA05C00), under one hold;
     * the load lines (IwlWorkerThread) read it at every new cause set, telling at which one it
     * disappears.  0xa5a5a5a5 = the NIC access was not granted */
    {
        IWL_BUS Bus;
        ULONG Chick = 0xA5A5A5A5, ChickRaw = 0xA5A5A5A5;

        IwlAdapterBus(&Bus, Adapter);
        if (Bus.GrabNicAccess(Bus.Context))
        {
            Chick = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
            ChickRaw = IwlBusReadPrph(&Bus, UREG_CHICK);
            Bus.ReleaseNicAccess(Bus.Context);
        }
        DPRINT1("IWLBE: chick written: 0x%08lx raw 0x%08lx\n", Chick, ChickRaw);
    }
    /* the interrupt-cause table before the firmware boots (pcie/trans.c:1382), the MSI mode only */
    if (!Adapter->MsixEnabled)
        IwlIctReset(Adapter);
    Adapter->DeviceEnabled = TRUE;
    return STATUS_SUCCESS;
}

NTSTATUS
IwlStartHardware(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;

    Status = IwlPrepareCardHw(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;

    IwlSoftwareReset(Adapter);
    Status = IwlPrepareCardHw(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;

    Status = IwlApmInit(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;

    IwlDisableInterrupts(Adapter);
    IwlEnableInterrupts(Adapter, CSR_INT_BIT_RF_KILL);
    DPRINT1("IWLBE: hardware started, radio switch %s\n",
            (IwlRead32(Adapter, CSR_GP_CNTRL) & CSR_GP_CNTRL_RFKILL) ? "on" : "off");
    return STATUS_SUCCESS;
}

static
VOID
IwlFreeFirmwareDram(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;

    for (i = 0; i < Adapter->FwDramCount; i++)
        IwlFreeDma(Adapter, &Adapter->FwDram[i]);
    Adapter->FwDramCount = 0;
    Adapter->FwDramImageCount = 0;
    IwlFreeDma(Adapter, &Adapter->ImlDma);
}

/* At ALIVE the boot ROM has copied the LMAC and UMAC image and the IML; the paging
 * sections after them are read by the running firmware and stay until the device stops
 * (pcie/ctxt-info.c iwl_pcie_init_fw_sec keeps dram->paging apart from dram->fw for
 * this reason; trans-gen2.c iwl_trans_pcie_gen2_fw_alive frees only the latter) */
static
VOID
IwlFreeLoadedImage(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;

    for (i = 0; i < Adapter->FwDramImageCount; i++)
        IwlFreeDma(Adapter, &Adapter->FwDram[i]);
    IwlFreeDma(Adapter, &Adapter->ImlDma);
}

static
VOID
IwlFreePnvmDram(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;

    for (i = 0; i < Adapter->PnvmDramCount; i++)
        IwlFreeDma(Adapter, &Adapter->PnvmDram[i]);
    Adapter->PnvmDramCount = 0;
}

VOID
IwlStopDevice(
    _In_ PIWL_ADAPTER Adapter)
{
    if (!Adapter->Registers)
        return;

    Adapter->FirmwareAlive = FALSE;
    Adapter->DeviceEnabled = FALSE;
    Adapter->Loading = FALSE;
    IwlDisableInterrupts(Adapter);
    if (!Adapter->MsixEnabled)
        IwlIctDisable(Adapter);
    Adapter->IntMask = 0;
    IwlClearBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_MAC_INIT);
    IwlSoftwareReset(Adapter);
    IwlFreeFirmwareDram(Adapter);
    IwlFreePnvmDram(Adapter);
    Adapter->CmdQueue.Ready = FALSE;
    Adapter->MgmtQueue.Ready = FALSE;
    Adapter->DataQueue.Ready = FALSE;
}

static
BOOLEAN
IwlAllocTxRing(
    _In_ PIWL_ADAPTER Adapter,
    _Out_ PIWL_TXQ Queue,
    _In_ USHORT Size,
    _In_ BOOLEAN WithBuffers)
{
    RtlZeroMemory(Queue, sizeof(*Queue));
    Queue->Size = Size;
    if (!IwlAllocDma(Adapter, &Queue->Tfds, (ULONG)Size * IWL_TFD_SIZE, FALSE))
        return FALSE;
    if (!WithBuffers)
        return TRUE;
    return IwlAllocDma(Adapter, &Queue->ByteCounts, IWL_BC_TABLE_SIZE, FALSE) &&
           IwlAllocDma(Adapter, &Queue->Buffers, IWL_TXQ_BUFFERS * IWL_TXQ_BUFFER_SIZE, FALSE);
}

static
VOID
IwlFreeTxRing(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue)
{
    IwlFreeDma(Adapter, &Queue->Tfds);
    IwlFreeDma(Adapter, &Queue->ByteCounts);
    IwlFreeDma(Adapter, &Queue->Buffers);
}

NTSTATUS
IwlAllocateRings(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i, Chunk, Index;

    if (!IwlAllocDma(Adapter, &Adapter->RxFreeBd, IWL_RX_RING_SIZE * IWL_RX_FREE_BD_SIZE, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->RxUsedBd, IWL_RX_RING_SIZE * IWL_RX_USED_BD_SIZE, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->RxStatus, 64, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->IctTable, IWL_ICT_SIZE, FALSE))
        return STATUS_INSUFFICIENT_RESOURCES;
    /* the device takes the table's address as bits 38:12 in a 32-bit register, beside the three
     * flag bits at 27, 28 and 31 (iwlict.h; pcie/rx.c:2226-2230 shifts the address by 12 and ORs the
     * flags): above 512 GiB the table is of no use and is released; CSR_INT alone carries the causes.
     * The receive rings and buffers may sit anywhere the device can address (above 4 GiB included) */
    if ((IwlDmaAddress(&Adapter->IctTable) >> 39) || (IwlDmaAddress(&Adapter->IctTable) & (IWL_ICT_SIZE - 1)))
    {
        DPRINT1("IWLBE: ict: table pa 0x%016llx unusable\n", IwlDmaAddress(&Adapter->IctTable));
        IwlFreeDma(Adapter, &Adapter->IctTable);
    }

    for (Chunk = 0; Chunk < IWL_RB_CHUNKS; Chunk++)
    {
        /* The device writes frames into these and the CPU reads them without a flush:
         * cached memory would hand back stale cache lines */
        if (!IwlAllocDma(Adapter, &Adapter->RxChunks[Chunk], IWL_RB_PER_CHUNK * IWL_RB_SIZE, FALSE))
            return STATUS_INSUFFICIENT_RESOURCES;
        for (i = 0; i < IWL_RB_PER_CHUNK; i++)
        {
            Index = Chunk * IWL_RB_PER_CHUNK + i;
            if (Index >= IWL_RX_POSTED)
                break;
            Adapter->RbVa[Index] = (PUCHAR)Adapter->RxChunks[Chunk].Va + i * IWL_RB_SIZE;
            Adapter->RbPa[Index] = IwlDmaAddress(&Adapter->RxChunks[Chunk]) + i * IWL_RB_SIZE;
        }
    }

    if (!IwlAllocTxRing(Adapter, &Adapter->CmdQueue, IWL_CMD_QUEUE_SIZE, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->CmdBuffers, IWL_CMD_BUFFERS * IWL_CMD_BUFFER_SIZE, FALSE) ||
        !IwlAllocTxRing(Adapter, &Adapter->MgmtQueue, IWL_TXQ_SIZE, TRUE) ||
        !IwlAllocTxRing(Adapter, &Adapter->DataQueue, IWL_TXQ_SIZE, TRUE))
        return STATUS_INSUFFICIENT_RESOURCES;

    if (!IwlAllocDma(Adapter, &Adapter->ContextInfo, PAGE_SIZE, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->PrphInfo, PAGE_SIZE, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->PrphScratch, PAGE_SIZE, FALSE) ||
        !IwlAllocDma(Adapter, &Adapter->PnvmDesc, IWL_PNVM_DESC_SIZE, FALSE))
        return STATUS_INSUFFICIENT_RESOURCES;

    C_ASSERT(IWL_PS_SIZE <= PAGE_SIZE);
    C_ASSERT(IWL_CI2_SIZE <= PAGE_SIZE);
    /* the receive ring as the reference allocates it for this family: 8192 descriptors, 16 bytes
     * the free one and 4 the used (pcie/rx.c:726-744 with iwl_trans_get_num_rbds), fewer buffers
     * posted than the ring holds */
    C_ASSERT(IWL_RX_RING_SIZE == 8192 && IWL_RX_POSTED < IWL_RX_RING_SIZE);
    C_ASSERT(IWL_RX_RING_SIZE * IWL_RX_FREE_BD_SIZE == 131072 && IWL_RX_RING_SIZE * IWL_RX_USED_BD_SIZE == 32768);
    return STATUS_SUCCESS;
}

VOID
IwlFreeRings(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;

    IwlFreeFirmwareDram(Adapter);
    IwlFreePnvmDram(Adapter);
    IwlFreeDma(Adapter, &Adapter->RxFreeBd);
    IwlFreeDma(Adapter, &Adapter->RxUsedBd);
    IwlFreeDma(Adapter, &Adapter->RxStatus);
    IwlFreeDma(Adapter, &Adapter->IctTable);
    for (i = 0; i < IWL_RB_CHUNKS; i++)
        IwlFreeDma(Adapter, &Adapter->RxChunks[i]);
    IwlFreeTxRing(Adapter, &Adapter->CmdQueue);
    IwlFreeDma(Adapter, &Adapter->CmdBuffers);
    IwlFreeTxRing(Adapter, &Adapter->MgmtQueue);
    IwlFreeTxRing(Adapter, &Adapter->DataQueue);
    IwlFreeDma(Adapter, &Adapter->ContextInfo);
    IwlFreeDma(Adapter, &Adapter->PrphInfo);
    IwlFreeDma(Adapter, &Adapter->PrphScratch);
    IwlFreeDma(Adapter, &Adapter->PnvmDesc);
}

static
VOID
IwlResetRx(
    _In_ PIWL_ADAPTER Adapter)
{
    RtlZeroMemory(Adapter->RxFreeBd.Va, Adapter->RxFreeBd.Length);
    RtlZeroMemory(Adapter->RxUsedBd.Va, Adapter->RxUsedBd.Length);
    RtlZeroMemory(Adapter->RxStatus.Va, Adapter->RxStatus.Length);

    /* the free ring stays zeroed until the first restock (IwlRestockRx): the reference's first write
     * of it is the ALIVE-cause restock (pcie/rx.c:2006-2015 -> iwl_pcie_rxmq_restock), after the
     * firmware configured the receive engine */
    Adapter->RxRead = 0;
    Adapter->RxWrite = 0;
    Adapter->RxInvalid = 0;
    Adapter->RxSkipFragment = FALSE;
}

static
VOID
IwlResetTxRing(
    _Inout_ PIWL_TXQ Queue)
{
    RtlZeroMemory(Queue->Tfds.Va, Queue->Tfds.Length);
    if (Queue->ByteCounts.Va)
        RtlZeroMemory(Queue->ByteCounts.Va, Queue->ByteCounts.Length);
    Queue->Read = 0;
    Queue->Write = 0;
}

/* The whole wait in milliseconds since a tick of KeQueryInterruptTime */
ULONG
IwlMillisecondsSince(
    _In_ PIWL_ADAPTER Adapter,
    _In_ LARGE_INTEGER Since)
{
    UNREFERENCED_PARAMETER(Adapter);
    return (ULONG)((KeQueryInterruptTime() - Since.QuadPart) / 10000);
}

static
ULONG
IwlLog2(
    _In_ ULONG Value)
{
    ULONG Result = 0;

    while (Value > 1)
    {
        Value >>= 1;
        Result++;
    }
    return Result;
}

static
BOOLEAN
IwlCopySection(
    _In_ PIWL_ADAPTER Adapter,
    _In_ const IWL_SECTION *Section,
    _Out_ PULONGLONG Address)
{
    PIWL_DMA Dma;

    if (Adapter->FwDramCount >= RTL_NUMBER_OF(Adapter->FwDram))
        return FALSE;

    Dma = &Adapter->FwDram[Adapter->FwDramCount];
    if (!IwlAllocDma(Adapter, Dma, Section->Length, FALSE))
        return FALSE;
    RtlCopyMemory(Dma->Va, Section->Data, Section->Length);
    Adapter->FwDramCount++;
    *Address = IwlDmaAddress(Dma);
    return TRUE;
}

/* The adapter's registers behind the bus the diagnostic reads use. The peripheral callbacks
 * write the HBUS registers directly: their caller holds NIC access. They are reached only
 * through the bus (the inlines of iwlboot.h pass Bus->Context); the iwlbe.bus_glue host test
 * fails any other use. */
static
VOID
IwlBusWrite32(
    _In_ PVOID Context,
    _In_ unsigned int Offset,
    _In_ unsigned int Value)
{
    IwlWrite32((PIWL_ADAPTER)Context, Offset, Value);
}

static
unsigned int
IwlBusRead32(
    _In_ PVOID Context,
    _In_ unsigned int Offset)
{
    return IwlRead32((PIWL_ADAPTER)Context, Offset);
}

static
VOID
IwlBusWrite8(
    _In_ PVOID Context,
    _In_ unsigned int Offset,
    _In_ unsigned char Value)
{
    IwlWrite8((PIWL_ADAPTER)Context, Offset, Value);
}

static
VOID
IwlBusWritePrph(
    _In_ PVOID Context,
    _In_ unsigned int Address,
    _In_ unsigned int Value)
{
    IwlWrite32((PIWL_ADAPTER)Context, HBUS_TARG_PRPH_WADDR, (Address & 0xFFFFFF) | (3UL << 24));
    IwlWrite32((PIWL_ADAPTER)Context, HBUS_TARG_PRPH_WDAT, Value);
}

static
unsigned int
IwlBusReadPrphCb(
    _In_ PVOID Context,
    _In_ unsigned int Address)
{
    PIWL_ADAPTER Adapter = Context;

    IwlWrite32(Adapter, HBUS_TARG_PRPH_RADDR, (Address & 0xFFFFFF) | (3UL << 24));
    return IwlRead32(Adapter, HBUS_TARG_PRPH_RDAT);
}

static
int
IwlBusGrabNicAccess(
    _In_ PVOID Context)
{
    return IwlGrabNicAccess((PIWL_ADAPTER)Context) ? 1 : 0;
}

static
VOID
IwlBusReleaseNicAccess(
    _In_ PVOID Context)
{
    IwlReleaseNicAccess((PIWL_ADAPTER)Context);
}

static
VOID
IwlAdapterBus(
    _Out_ PIWL_BUS Bus,
    _In_ PIWL_ADAPTER Adapter)
{
    Bus->Context = Adapter;
    Bus->Write32 = IwlBusWrite32;
    Bus->Read32 = IwlBusRead32;
    Bus->Write8 = IwlBusWrite8;
    Bus->WritePrph = IwlBusWritePrph;
    Bus->ReadPrph = IwlBusReadPrphCb;
    Bus->GrabNicAccess = IwlBusGrabNicAccess;
    Bus->ReleaseNicAccess = IwlBusReleaseNicAccess;
}

/* Text of the diagnostic lines, built in a fixed buffer so every item stays one line (the debug
 * print takes 512 bytes at most, sdk/lib/rtl/debug.c) */
static
VOID
IwlAppendText(
    _Inout_updates_(Capacity) PCHAR Buffer,
    _In_ ULONG Capacity,
    _Inout_ PULONG Used,
    _In_ PCSTR Text)
{
    while (*Text && *Used + 1 < Capacity)
        Buffer[(*Used)++] = *Text++;
    Buffer[*Used] = 0;
}

static
VOID
IwlAppendHex(
    _Inout_updates_(Capacity) PCHAR Buffer,
    _In_ ULONG Capacity,
    _Inout_ PULONG Used,
    _In_ ULONGLONG Value,
    _In_ ULONG Digits)
{
    static const CHAR Hex[] = "0123456789abcdef";

    if (*Used + Digits < Capacity)
    {
        while (Digits--)
            Buffer[(*Used)++] = Hex[(Value >> (Digits * 4)) & 0xF];
    }
    Buffer[*Used] = 0;
}

static
VOID
IwlAppendDec(
    _Inout_updates_(Capacity) PCHAR Buffer,
    _In_ ULONG Capacity,
    _Inout_ PULONG Used,
    _In_ ULONG Value)
{
    CHAR Digits[10];
    ULONG Count = 0;

    do
    {
        Digits[Count++] = (CHAR)('0' + Value % 10);
        Value /= 10;
    } while (Value);
    while (Count && *Used + 1 < Capacity)
        Buffer[(*Used)++] = Digits[--Count];
    Buffer[*Used] = 0;
}

static
VOID
IwlAppendChar(
    _Inout_updates_(Capacity) PCHAR Buffer,
    _In_ ULONG Capacity,
    _Inout_ PULONG Used,
    _In_ CHAR Char)
{
    if (*Used + 1 < Capacity)
        Buffer[(*Used)++] = Char;
    Buffer[*Used] = 0;
}

/* The cache type a shared-memory block actually received, read from its hardware page table entry:
 * the kernel maps its page tables into every address space (MI_AMD64_SELF_BASE and
 * MiAmd64SelfMapSlotAddress of ntos/mm/arch/amd64/hardware.h:33-44 with index 493 of
 * archdef.h:34: the page-directory slots at 0xfffff6fb40000000, the page-table slots at
 * 0xfffff68000000000) and dereferences them itself (boot.c:22).  The slot is addressed with the
 * kernel's arithmetic: the address shifted (21 at the page-directory level, 12 at the page-table
 * level) and masked to the 48-bit physical-address width (27 and 36 index bits,
 * hardware.h:33-43: the shift at :36, the mask at :42); a kernel address is sign-extended, so an
 * unmasked shift names a slot outside the self-map and faults.  MmIsAddressValid is no gate
 * here: it answers from the memory manager's own tables (ntio.c MmIsAddressValid ->
 * MiTranslateCurrentAddress), which do not describe the self-map region, and called every block
 * invalid.  An entry's bit 0 says present,
 * bit 7 a large page, bit 4 cache-disabled and bit 3 write-through (Intel SDM Vol. 3, figures
 * 4-11 and 4-14); the memory manager sets both for MiCacheNone and only write-through for
 * write-combined (amd64/pte.c:45-48).  'n' cache-disabled, 'w' write-through, 'c' cacheable,
 * 'u' unknown: the entry could not be read or is not present, never a guess. */
#ifdef _M_AMD64
/* The hardware entry mapping Va: its page-directory entry, or for a 4 KB page the page-table
 * entry under it; FALSE when a slot cannot be read or is not present */
static
BOOLEAN
IwlPteOf(
    _In_ const VOID *Va,
    _Out_ PULONGLONG Value)
{
    ULONGLONG Address = (ULONG_PTR)Va, Slot;

    Slot = 0xFFFFF6FB40000000ULL + (((Address >> 21) & ((1ULL << 27) - 1)) << 3);
    __try
    {
        *Value = *(volatile ULONGLONG *)(ULONG_PTR)Slot;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return FALSE;
    }
    if (!(*Value & 0x1))
        return FALSE;
    if (*Value & 0x80)
        return TRUE;

    Slot = 0xFFFFF68000000000ULL + (((Address >> 12) & ((1ULL << 36) - 1)) << 3);
    __try
    {
        *Value = *(volatile ULONGLONG *)(ULONG_PTR)Slot;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return FALSE;
    }
    return (*Value & 0x1) != 0;
}

static
CHAR
IwlCacheTypeOf(
    _In_ const VOID *Va)
{
    ULONGLONG Value;

    if (!IwlPteOf(Va, &Value))
        return 'u';
    if (Value & 0x10)
        return 'n';
    if (Value & 0x08)
        return 'w';
    return 'c';
}
#else
#define IwlCacheTypeOf(Va) 'u'
static
BOOLEAN
IwlPteOf(
    _In_ const VOID *Va,
    _Out_ PULONGLONG Value)
{
    UNREFERENCED_PARAMETER(Va);
    *Value = 0;
    return FALSE;
}
#endif

/* A second mapping of the receive status page and of the used ring's first page, non-cached:
 * MmMapIoSpace of the page's physical address with MmNonCached, which this kernel maps with the
 * cache-disable flags in the leaf entry (ntos/mm/sys/iospace.c MiMapIoSpace ->
 * MiCacheTypeLeafFlags).  The alive wait reads both mappings at the same samples (IwlLogRxSample):
 * entries the alias shows while the normal mapping shows none are the device's writes hidden by
 * the normal mapping's cache; the same in both means the delivery itself came late.  Diagnostic
 * only: nothing is written through the alias, and a page that did not map leaves its reads out */
BOOLEAN
IwlMapRxAlias(
    _Inout_ PIWL_ADAPTER Adapter)
{
    PHYSICAL_ADDRESS Pa;

    Pa = MmGetPhysicalAddress(Adapter->RxStatus.Va);
    Adapter->RxStatusNc = MmMapIoSpace(Pa, PAGE_SIZE, MmNonCached);
    Pa = MmGetPhysicalAddress(Adapter->RxUsedBd.Va);
    Adapter->RxUsedNc = MmMapIoSpace(Pa, PAGE_SIZE, MmNonCached);
    DPRINT1("IWLBE: rx alias: stts pa 0x%016llx va 0x%016llx(%c) nc 0x%016llx(%c) "
            "used pa 0x%016llx va 0x%016llx(%c) nc 0x%016llx(%c)\n",
            IwlDmaAddress(&Adapter->RxStatus), (ULONG_PTR)Adapter->RxStatus.Va, IwlCacheTypeOf(Adapter->RxStatus.Va),
            (ULONG_PTR)Adapter->RxStatusNc, Adapter->RxStatusNc ? IwlCacheTypeOf(Adapter->RxStatusNc) : '-',
            IwlDmaAddress(&Adapter->RxUsedBd), (ULONG_PTR)Adapter->RxUsedBd.Va, IwlCacheTypeOf(Adapter->RxUsedBd.Va),
            (ULONG_PTR)Adapter->RxUsedNc, Adapter->RxUsedNc ? IwlCacheTypeOf(Adapter->RxUsedNc) : '-');
    return Adapter->RxStatusNc && Adapter->RxUsedNc;
}

VOID
IwlUnmapRxAlias(
    _Inout_ PIWL_ADAPTER Adapter)
{
    if (Adapter->RxStatusNc)
    {
        MmUnmapIoSpace(Adapter->RxStatusNc, PAGE_SIZE);
        Adapter->RxStatusNc = NULL;
    }
    if (Adapter->RxUsedNc)
    {
        MmUnmapIoSpace(Adapter->RxUsedNc, PAGE_SIZE);
        Adapter->RxUsedNc = NULL;
    }
}

static
ULONGLONG
IwlMemLe64(
    _In_reads_bytes_(8) const UCHAR *Data)
{
    return (ULONGLONG)IwlLe32(Data) | ((ULONGLONG)IwlLe32(Data + 4) << 32);
}

/* The firmware's view of the host memory: the addresses handed to the boot ROM, every image
 * block with its size, whether any crosses a 4 GB boundary (pcie/ctxt-info.c refuses such
 * blocks for the images) and the cache type each block received */
static
VOID
IwlLogFwMap(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Lmac,
    _In_ ULONG Umac,
    _In_ ULONG Paging)
{
    ULONGLONG Pa, Low, Entry, Frame;
    ULONG i, First, Cross = 0, Align = 0, Total = 0, Used;
    CHAR Flags[RTL_NUMBER_OF(Adapter->FwDram) + 1], Text[512];

    DPRINT1("IWLBE: fw map: ctxt 0x%016llx(%c) scratch 0x%016llx(%c) info 0x%016llx(%c) iml 0x%016llx+%lu(%c) "
            "lmac0 0x%016llx(%c) umac0 0x%016llx(%c) paging0 0x%016llx(%c)\n",
            IwlDmaAddress(&Adapter->ContextInfo), IwlCacheTypeOf(Adapter->ContextInfo.Va),
            IwlDmaAddress(&Adapter->PrphScratch), IwlCacheTypeOf(Adapter->PrphScratch.Va),
            IwlDmaAddress(&Adapter->PrphInfo), IwlCacheTypeOf(Adapter->PrphInfo.Va),
            IwlDmaAddress(&Adapter->ImlDma), Adapter->Fw.ImlLength, IwlCacheTypeOf(Adapter->ImlDma.Va),
            Lmac ? IwlDmaAddress(&Adapter->FwDram[0]) : 0, Lmac ? IwlCacheTypeOf(Adapter->FwDram[0].Va) : '-',
            Umac ? IwlDmaAddress(&Adapter->FwDram[Lmac]) : 0, Umac ? IwlCacheTypeOf(Adapter->FwDram[Lmac].Va) : '-',
            Paging ? IwlDmaAddress(&Adapter->FwDram[Lmac + Umac]) : 0,
            Paging ? IwlCacheTypeOf(Adapter->FwDram[Lmac + Umac].Va) : '-');

    /* the slot read is the one mapping the block: the entry's frame (MI_AMD64_PTE_FRAME of
     * hardware.h:27, a large page's low bits cleared) is the physical address the bus gave it */
    if (IwlPteOf(Adapter->ContextInfo.Va, &Entry))
    {
        Pa = IwlDmaAddress(&Adapter->ContextInfo);
        Frame = Entry & 0x000FFFFFFFFFF000ULL;
        if (Entry & 0x80)
        {
            Frame &= ~0x1FFFFFULL;
            Pa &= ~0x1FFFFFULL;
        }
        else
            Pa &= ~0xFFFULL;
        DPRINT1("IWLBE: cache letter check: va 0x%016llx pte 0x%016llx frame 0x%016llx pa 0x%016llx %s\n",
                (ULONG_PTR)Adapter->ContextInfo.Va, Entry, Frame, Pa, Frame == Pa ? "match" : "MISMATCH");
    }
    else
        DPRINT1("IWLBE: cache letter check: va 0x%016llx no entry\n", (ULONG_PTR)Adapter->ContextInfo.Va);

    for (i = 0; i < Adapter->FwDramCount; i++)
    {
        Pa = IwlDmaAddress(&Adapter->FwDram[i]);
        if (((Pa ^ (Pa + Adapter->FwDram[i].Length)) >> 32) != 0)
            Cross++;
        Low = Pa & ~(Pa - 1);
        if (!Align || Low < Align)
            Align = (ULONG)Low;
        Flags[i] = IwlCacheTypeOf(Adapter->FwDram[i].Va);
        Total += Adapter->FwDram[i].Length;
    }
    Flags[i] = 0;
    DPRINT1("IWLBE: fw sec: %lu blocks %lu bytes, 4gb-cross %lu, base-align 0x%lx, cache %s\n",
            Adapter->FwDramCount, Total, Cross, Align, Flags);

    for (First = 0; First < Adapter->FwDramCount; First += 16)
    {
        Used = 0;
        IwlAppendText(Text, sizeof(Text), &Used, "IWLBE: fw sec ");
        IwlAppendDec(Text, sizeof(Text), &Used, First);
        IwlAppendText(Text, sizeof(Text), &Used, "-");
        IwlAppendDec(Text, sizeof(Text), &Used, min(First + 15, Adapter->FwDramCount - 1));
        IwlAppendText(Text, sizeof(Text), &Used, ":");
        for (i = First; i < Adapter->FwDramCount && i < First + 16; i++)
        {
            IwlAppendText(Text, sizeof(Text), &Used, " ");
            IwlAppendHex(Text, sizeof(Text), &Used, IwlDmaAddress(&Adapter->FwDram[i]), 16);
            IwlAppendText(Text, sizeof(Text), &Used, "+");
            IwlAppendDec(Text, sizeof(Text), &Used, Adapter->FwDram[i].Length);
        }
        DPRINT1("%s\n", Text);
    }
}

/* The receive rings as the host built them and the values the firmware configures its receive
 * engine from: the peripheral scratch's control block and the context information */
static
VOID
IwlLogRxMap(
    _In_ PIWL_ADAPTER Adapter)
{
    const UCHAR *Scratch = Adapter->PrphScratch.Va, *Info = Adapter->ContextInfo.Va;

    DPRINT1("IWLBE: rx map: free 0x%016llx(%c) used 0x%016llx(%c) stts 0x%016llx(%c) ict 0x%016llx(%c) rb0 0x%016llx+%lu(%c) "
            "rbs %lu ring %lu cb %lu\n",
            IwlDmaAddress(&Adapter->RxFreeBd), IwlCacheTypeOf(Adapter->RxFreeBd.Va),
            IwlDmaAddress(&Adapter->RxUsedBd), IwlCacheTypeOf(Adapter->RxUsedBd.Va),
            IwlDmaAddress(&Adapter->RxStatus), IwlCacheTypeOf(Adapter->RxStatus.Va),
            IwlDmaAddress(&Adapter->IctTable), Adapter->IctTable.Va ? IwlCacheTypeOf(Adapter->IctTable.Va) : '-',
            Adapter->RbPa[0], IWL_RB_SIZE, Adapter->RbVa[0] ? IwlCacheTypeOf(Adapter->RbVa[0]) : '-', IWL_RX_POSTED,
            IWL_RX_RING_SIZE, IwlLog2(IWL_RX_RING_SIZE));
    DPRINT1("IWLBE: rx cfg: control 0x%08lx ext 0x%08lx rbd 0x%016llx rbd-rsvd 0x%08lx ci-ver %u/%u "
            "cr_head 0x%016llx tr_tail 0x%016llx cr_tail 0x%016llx mtr 0x%016llx+%u mcr 0x%016llx+%u\n",
            IwlLe32(Scratch + IWL_PS_CONTROL), IwlLe32(Scratch + IWL_PS_CONTROL + 4),
            IwlMemLe64(Scratch + IWL_PS_RBD), IwlLe32(Scratch + IWL_PS_RBD + 8),
            IwlLe16(Info + IWL_CI2_VERSION), IwlLe16(Info + IWL_CI2_VERSION + 2),
            IwlMemLe64(Info + IWL_CI2_CR_HEAD), IwlMemLe64(Info + IWL_CI2_TR_TAIL),
            IwlMemLe64(Info + IWL_CI2_CR_TAIL), IwlMemLe64(Info + IWL_CI2_MTR_BASE), IwlLe16(Info + IWL_CI2_MTR_SIZE),
            IwlMemLe64(Info + IWL_CI2_MCR_BASE), IwlLe16(Info + IWL_CI2_MCR_SIZE));
}

/* At the end of an unsuccessful wait (IwlLogBootEnd), never before the kick: the reference touches
 * nothing between the kick's prerequisites and the kick (pcie/trans-gen2.c:560-597), so the
 * peripheral path is read back only once the firmware has failed to answer. The echo is a
 * written register (UREG_CHICK carries the interrupt mode bit, iwl-prph.h:455-457) and the
 * receive engine's status in the AX210 address space the reference polls (iwl-fh.h:381-384,
 * bit 31 = receive DMA idle) */
static
VOID
IwlLogPrphEcho(
    _In_ PIWL_ADAPTER Adapter)
{
    IWL_BUS Bus;
    ULONG Chick = 0xA5A5A5A5, Status = 0xA5A5A5A5;

    /* the two reads under one NIC-access hold, through the bus (iwlbe.bus_glue) */
    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        Chick = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
        Status = IwlBusReadPrph(&Bus, RFH_GEN_STATUS_AX210 + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: prph echo: chick 0x%08lx rfh 0x%08lx ltr 0x%08lx hwcauses 0x%08lx gp 0x%08lx\n",
            Chick, Status, IwlRead32(Adapter, CSR_LTR_LAST_MSG), IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD),
            IwlRead32(Adapter, CSR_GP_CNTRL));
}

/* UREG_CHICK's interrupt-mode bit of the driver's mode (bit 24 the MSI mode, iwl-prph.h:456; bit 25
 * the MSI-X mode, :457) and how the lines that read the register back name it */
#define IWL_CHICK_MODE_NAME(Adapter)  ((Adapter)->MsixEnabled ? "msix-bit25" : "msi-bit24")

FORCEINLINE
ULONG
IwlChickModeBit(
    _In_ PIWL_ADAPTER Adapter)
{
    return Adapter->MsixEnabled ? UREG_CHICK_MSIX_ENABLE : UREG_CHICK_MSI_ENABLE;
}

/* The interrupt-mode bit at the ALIVE cause, before the write pointer goes out: UREG_CHICK read,
 * written again with the mode the host set before the kick (iwl-prph.h:455-457), read back.
 * The reference writes the bit once before the firmware boots (pcie/trans.c:1144-1145, from
 * _iwl_trans_pcie_start_hw:1831) and again after a hardware reset (iwl_trans_pcie_d3_resume,
 * pcie/trans.c:1565-1572, "since HW reset erased it"); its gen2 alive path only resets the ICT
 * table and re-enables the interrupts (trans-gen2.c:376-401).  Measured: the bit reads clear at
 * the restock's first line, while the firmware runs.  0xa5a5a5a5 = the NIC access was not granted */
static
VOID
IwlRearmChickAtAlive(
    _In_ PIWL_ADAPTER Adapter)
{
    IWL_BUS Bus;
    ULONG Before = 0xA5A5A5A5, After = 0xA5A5A5A5;

    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        Before = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    IwlWritePrph(Adapter, UREG_CHICK + IWL_UMAC_PRPH_OFFSET, IwlChickModeBit(Adapter));
    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        After = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: alive chick: before 0x%08lx after 0x%08lx\n", Before, After);
}

/* The write pointer of the receive ring (pcie/rx.c iwl_pcie_rxq_inc_wr_ptr, family >= BZ:
 * HBUS_TARG_WRPTR with the queue's id above bit 16, the count rounded down to 8).  The first
 * write after the kick goes out on the ALIVE cause; it tells the alive wait's sampler to begin
 * reading the receive engine's status (IwlLogRxSample) */
static
VOID
IwlRestockRx(
    _In_ PIWL_ADAPTER Adapter)
{
    const UCHAR *Free = Adapter->RxFreeBd.Va;
    IWL_BUS Bus;
    ULONG Chick = 0xA5A5A5A5, i, Written;

    KeMemoryBarrier();
    /* The first restock, on the ALIVE cause, is the free ring's first write (pcie/rx.c:2006-2015
     * -> iwl_pcie_rxmq_restock:246-288 -> iwl_pcie_restock_bd:222-241): every buffer is free and
     * each gets its entry (id, address) at the write index, as the later restocks take the entries
     * the worker recycled (IwlServiceRx); the pointer follows the entries */
    if (!Adapter->RxRestocked && InterlockedCompareExchange(&Adapter->RxRestockTaken, 1, 0) == 0)
    {
        for (i = 0; i < IWL_RX_POSTED; i++)
        {
            IwlPutLe16((PUCHAR)Adapter->RxFreeBd.Va + Adapter->RxWrite * IWL_RX_FREE_BD_SIZE, i + 1);
            IwlPutLe64((PUCHAR)Adapter->RxFreeBd.Va + Adapter->RxWrite * IWL_RX_FREE_BD_SIZE + 8, Adapter->RbPa[i]);
            Adapter->RxWrite = (Adapter->RxWrite + 1) & (IWL_RX_RING_SIZE - 1);
        }
    }
    Written = (Adapter->RxWrite & ~7UL) | IWL_RX_QUEUE_WRPTR(0);
    if (!Adapter->RxRestocked)
    {
        Adapter->RxWrptrValue = Written;
        Adapter->RxRestockMs = IwlMillisecondsSince(Adapter, Adapter->KickTick);
    }
    IwlWrite32(Adapter, HBUS_TARG_WRPTR, Written);
    Adapter->RxRestocked = TRUE;

    /* Right after the write, twice at most while the firmware boots: UREG_CHICK read back before
     * anything else (the interrupt-mode bit the host wrote before the kick, iwl-prph.h:455-457;
     * read here it shows the mode during the run, where the boot-end echo only shows it after the
     * error), then the write pointer read back and the free ring's first entry as the CPU sees it.
     * The free ring's index registers of the RFH (iwl-fh.h:334-341) are not read here: both answered
     * 0xbad0f1f2 on the BZ device in images #7 and #8, and the reference never reads them (it writes
     * them only in the multi-queue init of the non-gen2 families, pcie/rx.c iwl_pcie_rx_mq_hw_init:947-948,
     * which the gen2 path does not take); the configuration dump (IwlLogRfhRegs) reads them at its
     * three moments and logs what comes back.  0xa5a5a5a5 = the NIC access was not granted */
    if (!Adapter->Loading || InterlockedIncrement(&Adapter->RxRestockLines) > IWL_RESTOCK_TRACE_MAX)
        return;
    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        Chick = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: rx restock %lu ms: wrptr 0x%08lx read-back 0x%08lx write %lu free0 id %lu pa 0x%016llx "
            "chick 0x%08lx %s %s isr %lu dpc %lu\n",
            Adapter->RxRestockMs, Written, IwlRead32(Adapter, HBUS_TARG_WRPTR),
            Adapter->RxWrite, IwlLe16(Free), (ULONGLONG)IwlLe32(Free + 8) | ((ULONGLONG)IwlLe32(Free + 12) << 32),
            Chick, IWL_CHICK_MODE_NAME(Adapter), (Chick & IwlChickModeBit(Adapter)) ? "set" : "clear",
            (ULONG)Adapter->IsrEntries, (ULONG)Adapter->DpcEntries);
}

/* The alive wait's comparison of the two mappings of the receive rings at one sample: the status
 * word's closed count and the first entries of the used ring as the normal mapping shows them,
 * then as the non-cached alias does (IwlMapRxAlias); an entry beyond the alias's page reads - */
static
VOID
IwlLogRxAlias(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Milliseconds)
{
    const UCHAR *Used = Adapter->RxUsedBd.Va, *UsedNc = Adapter->RxUsedNc;
    CHAR Text[256];
    ULONG i, Length, Index;

    Length = 0;
    IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: rx alias ");
    IwlAppendDec(Text, sizeof(Text), &Length, Milliseconds);
    IwlAppendText(Text, sizeof(Text), &Length, " ms: map closed 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, IwlLe16(Adapter->RxStatus.Va), 3);
    IwlAppendText(Text, sizeof(Text), &Length, " used");
    for (i = 0; i < IWL_RX_ALIAS_ENTRIES; i++)
    {
        Index = (Adapter->RxRead + i) & (IWL_RX_RING_SIZE - 1);
        IwlAppendText(Text, sizeof(Text), &Length, " ");
        IwlAppendHex(Text, sizeof(Text), &Length, IwlLe32(Used + Index * IWL_RX_USED_BD_SIZE), 8);
    }
    IwlAppendText(Text, sizeof(Text), &Length, " | nc closed 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, IwlLe16(Adapter->RxStatusNc) & 0xFFF, 3);
    IwlAppendText(Text, sizeof(Text), &Length, " used");
    for (i = 0; i < IWL_RX_ALIAS_ENTRIES; i++)
    {
        Index = (Adapter->RxRead + i) & (IWL_RX_RING_SIZE - 1);
        IwlAppendText(Text, sizeof(Text), &Length, " ");
        IwlAppendHex(Text, sizeof(Text), &Length,
                     Index < PAGE_SIZE / IWL_RX_USED_BD_SIZE ? IwlLe32(UsedNc + Index * IWL_RX_USED_BD_SIZE) : 0xFFFFFFFFULL,
                     8);
    }
    DPRINT1("%s\n", Text);
}

/* The receive engine's configuration as the card holds it, the same list at three moments of a
 * load: in the worker when it sees the ALIVE cause (right after the service routine's write of the
 * pointer, before any frame), in the alive wait right after its second write of the pointer
 * (IwlLogRxSample), and in the error report (IwlReportError). Every register of the RFH list of
 * iwlhw.h is read through the bus under one NIC-access hold, with the umac offset the reference's
 * accessor adds (iwl-trans.h:1033-1036), and HBUS_TARG_WRPTR raw beside the writes, in two lines:
 * the enable and configuration words with the write pointer, then the base addresses (low and high
 * dword) and the index registers of queue 0 and of queue 1. A word the card does not answer reads
 * 0xbad0f1f2 and is logged as is; 0xa5a5a5a5 = the NIC access was not granted. The callers run at
 * passive level only: nothing is read here from the service routine, and nothing is written */
static const ULONG IwlRfhRegAddresses[] =
{
    RFH_RXF_RXQ_ACTIVE, RFH_GEN_CFG, RFH_RXF_DMA_CFG_AX210, RFH_GEN_STATUS_AX210,
    RFH_Q_FRBDCB_BA_LSB(0), RFH_Q_FRBDCB_BA_LSB(0) + 4,
    RFH_Q_URBDCB_BA_LSB(0), RFH_Q_URBDCB_BA_LSB(0) + 4,
    RFH_Q_URBD_STTS_WPTR_LSB(0), RFH_Q_URBD_STTS_WPTR_LSB(0) + 4,
    RFH_Q_FRBDCB_WIDX(0), RFH_Q_FRBDCB_RIDX(0), RFH_Q_URBDCB_WIDX(0),
    RFH_Q_FRBDCB_BA_LSB(1), RFH_Q_FRBDCB_BA_LSB(1) + 4,
    RFH_Q_URBDCB_BA_LSB(1), RFH_Q_URBDCB_BA_LSB(1) + 4,
    RFH_Q_URBD_STTS_WPTR_LSB(1), RFH_Q_URBD_STTS_WPTR_LSB(1) + 4,
    RFH_Q_FRBDCB_WIDX(1), RFH_Q_FRBDCB_RIDX(1), RFH_Q_URBDCB_WIDX(1)
};

static
VOID
IwlLogRfhRegs(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PCSTR Tag)
{
    static const PCSTR Names[RTL_NUMBER_OF(IwlRfhRegAddresses) + 1] =
    {
        "RXQ_ACTIVE", "GEN_CFG", "DMA_CFG", "GEN_STATUS", "WRPTR",
        "Q0_FRBDCB_BA_LSB", "Q0_FRBDCB_BA_MSB", "Q0_URBDCB_BA_LSB", "Q0_URBDCB_BA_MSB",
        "Q0_URBD_STTS_WPTR_LSB", "Q0_URBD_STTS_WPTR_MSB",
        "Q0_FRBDCB_WIDX", "Q0_FRBDCB_RIDX", "Q0_URBDCB_WIDX",
        "Q1_FRBDCB_BA_LSB", "Q1_FRBDCB_BA_MSB", "Q1_URBDCB_BA_LSB", "Q1_URBDCB_BA_MSB",
        "Q1_URBD_STTS_WPTR_LSB", "Q1_URBD_STTS_WPTR_MSB",
        "Q1_FRBDCB_WIDX", "Q1_FRBDCB_RIDX", "Q1_URBDCB_WIDX"
    };
    /* the write pointer (a control register, read raw) between the status word and the queue's base
     * addresses: the registers after it take the next slot each */
    ULONG Values[RTL_NUMBER_OF(Names)], i, First, Length;
    CHAR Text[512];
    IWL_BUS Bus;

    for (i = 0; i < RTL_NUMBER_OF(Values); i++)
        Values[i] = 0xA5A5A5A5;
    Values[4] = IwlRead32(Adapter, HBUS_TARG_WRPTR);
    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        for (i = 0; i < RTL_NUMBER_OF(IwlRfhRegAddresses); i++)
            Values[i < 4 ? i : i + 1] = IwlBusReadPrph(&Bus, IwlRfhRegAddresses[i] + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }

    /* two lines, eleven items and twelve, each within the debug print's 512 bytes */
    for (i = 0; i < 2; i++)
    {
        Length = 0;
        IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: rfh regs ");
        IwlAppendText(Text, sizeof(Text), &Length, Tag);
        IwlAppendText(Text, sizeof(Text), &Length, " ");
        IwlAppendDec(Text, sizeof(Text), &Length, IwlMillisecondsSince(Adapter, Adapter->KickTick));
        IwlAppendText(Text, sizeof(Text), &Length, i ? " ms 2/2:" : " ms 1/2:");
        for (First = i * 11; First < i * 11 + (i ? 12 : 11); First++)
        {
            IwlAppendText(Text, sizeof(Text), &Length, " ");
            IwlAppendText(Text, sizeof(Text), &Length, Names[First]);
            IwlAppendText(Text, sizeof(Text), &Length, " 0x");
            IwlAppendHex(Text, sizeof(Text), &Length, Values[First], 8);
        }
        DPRINT1("%s\n", Text);
    }
}

/* The receive engine during the alive wait, from the waiter's samples (ucode.c): both interrupt
 * registers at every sample, one line at the first at which the device shows a receive interrupt
 * (CSR_FH_INT_STATUS's receive channels or CSR_INT bit 31 = FH_RX, iwl-csr.h:196, 223-224); the
 * status word and the first used entries through the normal mapping and through the non-cached
 * alias at the first sample with a closed count in either and at the two after it; then the first
 * sample at which the status word's closed count differs from the last one logs one line with the
 * interrupt registers raw at that moment, the receive engine's status (RFH_GEN_STATUS_AX210, the
 * AX210 address the reference polls, iwl-fh.h:381) and UREG_CHICK read back (bit 24 is the MSI
 * mode the host wrote before the kick, iwl-prph.h:455-456; the boot-end echo reads it after the
 * error), the raw status word and the used entries 0 to 3 at their absolute indices as they are at
 * that instant; a count that keeps changing logs at most IWL_RX_TRACE_MAX lines in all.  From the
 * restock on (IwlRestockRx) every sample also reads the receive engine's status register and logs
 * it whenever it changes, at most IWL_RX_RFH_LINES lines: raw, its idle bits 29/30/31 named as
 * iwl-fh.h:382-384 defines them (RBD_FETCH_IDLE, SRAM_DMA_IDLE, RXF_DMA_IDLE), the rest of the word
 * raw, so the next log tells whether the engine fetched buffers between the restock and the error,
 * with the free ring's first entry (its id and address as the host posted it) and the used ring's
 * first two entries at their absolute indices as the CPU sees them at that instant, telling whether
 * anything rewrote what the host posted before the kick.  Right after the second write of the
 * pointer (IWL_RX_WRPTR_AGAIN_MS) the receive engine's whole configuration is dumped beside the
 * status read (IwlLogRfhRegs, "again").  The registers are the device's own word,
 * never stale; nothing reaches a peripheral before the restock, and the peripheral reads go through
 * the bus (iwlbe.bus_glue). */
VOID
IwlLogRxSample(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Milliseconds)
{
    const UCHAR *Used = Adapter->RxUsedBd.Va, *Free = Adapter->RxFreeBd.Va;
    ULONG Closed, Count, Lines, Int, Fh, Read, MsixFh;
    ULONG Chick = 0xA5A5A5A5, Rfh = 0xA5A5A5A5;
    IWL_BUS Bus;

    Int = IwlRead32(Adapter, CSR_INT);
    Fh = IwlRead32(Adapter, CSR_FH_INT_STATUS);
    /* the MSI-X block's flow handler causes beside them: receive queue 0 is the receive interrupt
     * in that mode (MSIX_FH_INT_CAUSES_Q(0), pcie/rx.c:2324-2333), raw as the first-closed line
     * prints it */
    MsixFh = IwlRead32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD);
    Closed = IwlLe16(Adapter->RxStatus.Va);
    if (!Adapter->RxIntSeen &&
        ((Fh & (CSR_FH_INT_BIT_RX_CHNL0 | CSR_FH_INT_BIT_RX_CHNL1)) || (Int & CSR_INT_BIT_FH_RX) ||
         (MsixFh & MSIX_FH_INT_CAUSES_Q(0))))
    {
        Adapter->RxIntSeen = TRUE;
        DPRINT1("IWLBE: rx int first %lu ms: int 0x%08lx fh 0x%08lx msix-fh 0x%08lx closed 0x%04lx\n",
                Milliseconds, Int, Fh, MsixFh, Closed);
    }

    /* the receive engine's status since the restock: one line whenever the word changes */
    if (Adapter->RxRestocked)
    {
        IwlAdapterBus(&Bus, Adapter);
        if (Bus.GrabNicAccess(Bus.Context))
        {
            Rfh = IwlBusReadPrph(&Bus, RFH_GEN_STATUS_AX210 + IWL_UMAC_PRPH_OFFSET);
            Bus.ReleaseNicAccess(Bus.Context);
        }
        if (Rfh != Adapter->RfhSeen)
        {
            Adapter->RfhSeen = Rfh;
            if (InterlockedIncrement(&Adapter->RfhLines) <= IWL_RX_RFH_LINES)
                DPRINT1("IWLBE: rx rfh %lu ms: rfh 0x%08lx rbd-fetch-idle %lu sram-dma-idle %lu rxf-dma-idle %lu "
                        "other 0x%08lx free0 id %lu pa 0x%016llx used0 0x%08lx used1 0x%08lx\n",
                        Milliseconds, Rfh, (Rfh & RFH_GEN_STATUS_RBD_FETCH_IDLE) != 0,
                        (Rfh & RFH_GEN_STATUS_SRAM_DMA_IDLE) != 0, (Rfh & RFH_GEN_STATUS_RXF_DMA_IDLE) != 0,
                        Rfh & ~(RFH_GEN_STATUS_RBD_FETCH_IDLE | RFH_GEN_STATUS_SRAM_DMA_IDLE | RFH_GEN_STATUS_RXF_DMA_IDLE),
                        IwlLe16(Free), (ULONGLONG)IwlLe32(Free + 8) | ((ULONGLONG)IwlLe32(Free + 12) << 32),
                        IwlLe32(Used), IwlLe32(Used + IWL_RX_USED_BD_SIZE));
        }

        /* the write pointer a second time, IWL_RX_WRPTR_AGAIN_MS after the first write went out
         * (IwlRestockRx), the same word: the engine's status read before and after tells whether
         * a later pointer write starts the fetch, and the configuration dump follows the write.
         * This time the word is written under a NIC-access hold (IwlGrabNicAccess) and read back
         * under the same hold before it is released: a read-back of the word says the pointer reached
         * the register, 0xa5a5a5a5 that access was not granted (the write then went out without the
         * hold, as the first one, and nothing was read); the status read follows in the same hold.
         * Then the trigger register of the write path before BZ (pcie/rx.c iwl_pcie_rxq_inc_wr_ptr:200-202,
         * RFH_Q0_FRBDCB_WIDX_TRG, iwl-fh.h:337) gets the count alone, the queue's id above bit 16
         * dropped (IWL_RX_QUEUE_WRPTR), and is read back without the hold: a CSR-space register,
         * which the family may or may not answer (0xbad0f1f2 = it does not) */
        if (Milliseconds - Adapter->RxRestockMs >= IWL_RX_WRPTR_AGAIN_MS &&
            InterlockedCompareExchange(&Adapter->RxWrptrAgain, 1, 0) == 0)
        {
            ULONG RfhBefore = Rfh, RfhAfter = 0xA5A5A5A5, ReadBack = 0xA5A5A5A5, Trg = 0xA5A5A5A5;
            int Access;

            IwlAdapterBus(&Bus, Adapter);
            Access = Bus.GrabNicAccess(Bus.Context);
            IwlWrite32(Adapter, HBUS_TARG_WRPTR, Adapter->RxWrptrValue);
            if (Access)
            {
                ReadBack = IwlRead32(Adapter, HBUS_TARG_WRPTR);
                RfhAfter = IwlBusReadPrph(&Bus, RFH_GEN_STATUS_AX210 + IWL_UMAC_PRPH_OFFSET);
                Bus.ReleaseNicAccess(Bus.Context);
            }
            IwlWrite32(Adapter, RFH_Q0_FRBDCB_WIDX_TRG, Adapter->RxWrptrValue & 0xFFFFUL);
            Trg = IwlRead32(Adapter, RFH_Q0_FRBDCB_WIDX_TRG);
            DPRINT1("IWLBE: wrptr access %lu ms: wrote 0x%08lx read 0x%08lx trg 0x%08lx\n",
                    Milliseconds, Adapter->RxWrptrValue, ReadBack, Trg);
            /* the receive engine's configuration right after the second write (IwlLogRfhRegs) */
            IwlLogRfhRegs(Adapter, "again");
            DPRINT1("IWLBE: wrptr again %lu ms: wrptr 0x%08lx rfh before 0x%08lx after 0x%08lx\n",
                    Milliseconds, Adapter->RxWrptrValue, RfhBefore, RfhAfter);
        }
    }

    if (Adapter->RxStatusNc && Adapter->RxUsedNc && (Closed || (IwlLe16(Adapter->RxStatusNc) & 0xFFF)) &&
        InterlockedIncrement(&Adapter->RxAliasLines) <= IWL_RX_ALIAS_LINES)
        IwlLogRxAlias(Adapter, Milliseconds);

    if (Closed == Adapter->RxClosedSeen)
        return;
    Lines = (ULONG)InterlockedIncrement(&Adapter->RxTraceLines);
    Adapter->RxClosedSeen = Closed;
    if (Lines > IWL_RX_TRACE_MAX)
        return;

    /* the frames closed and not yet consumed: the closed count minus the host's read pointer, both
     * taken at this instant and masked to the ring; a read pointer ahead of the sampled count means
     * the worker consumed the frames on a fresher count than the sample's (its normal mapping
     * lagged), so nothing is pending and the count shows zero */
    Read = Adapter->RxRead;
    Count = (Closed - Read) & (IWL_RX_RING_SIZE - 1);
    if (Count > IWL_RX_RING_SIZE / 2)
        Count = 0;
    if (Lines > 1)
    {
        DPRINT1("IWLBE: rx closed %lu ms: closed 0x%04lx count %lu read 0x%04lx int 0x%08lx fh 0x%08lx\n",
                Milliseconds, Closed, Count, Read, Int, Fh);
        return;
    }

    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        Rfh = IwlBusReadPrph(&Bus, RFH_GEN_STATUS_AX210 + IWL_UMAC_PRPH_OFFSET);
        Chick = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: rx first closed %lu ms: closed 0x%04lx stts 0x%04lx count %lu read 0x%04lx used 0x%08lx 0x%08lx 0x%08lx 0x%08lx "
            "int 0x%08lx fh 0x%08lx msix-hw 0x%08lx msix-fh 0x%08lx rfh 0x%08lx chick 0x%08lx msi-bit24 %s isr %lu dpc %lu\n",
            Milliseconds, Closed, IwlLe16(Adapter->RxStatus.Va), Count, Read,
            IwlLe32(Used), IwlLe32(Used + IWL_RX_USED_BD_SIZE), IwlLe32(Used + 2 * IWL_RX_USED_BD_SIZE),
            IwlLe32(Used + 3 * IWL_RX_USED_BD_SIZE),
            Int, Fh,
            IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD), IwlRead32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD), Rfh,
            Chick, IWL_CHICK_MODE_NAME(Adapter), (Chick & IwlChickModeBit(Adapter)) ? "set" : "clear",
            (ULONG)Adapter->IsrEntries, (ULONG)Adapter->DpcEntries);
}

static
ULONG
IwlCountSections(
    _In_ const IWL_FIRMWARE *Fw,
    _In_ ULONG Start)
{
    ULONG i;

    for (i = Start; i < Fw->SectionCount; i++)
    {
        if (Fw->Sections[i].Offset == IWL_SEC_CPU_SEPARATOR || Fw->Sections[i].Offset == IWL_SEC_PAGING_SEPARATOR)
            break;
    }
    return i - Start;
}

static
NTSTATUS
IwlBuildContextInfo(
    _In_ PIWL_ADAPTER Adapter)
{
    const IWL_FIRMWARE *Fw = &Adapter->Fw;
    ULONGLONG LmacAddr[IWL_CI_DRAM_ENTRIES], UmacAddr[IWL_CI_DRAM_ENTRIES], PagingAddr[IWL_CI_DRAM_ENTRIES];
    ULONG Lmac, Umac, Paging, i;

    Lmac = IwlCountSections(Fw, 0);
    Umac = IwlCountSections(Fw, Lmac + 1);
    Paging = IwlCountSections(Fw, Lmac + Umac + 2);
    if (Lmac > IWL_CI_DRAM_ENTRIES || Umac > IWL_CI_DRAM_ENTRIES || Paging > IWL_CI_DRAM_ENTRIES ||
        Lmac + Umac + 2 > Fw->SectionCount || !Fw->Iml)
    {
        DPRINT1("IWLBE: bad firmware layout (lmac %lu umac %lu paging %lu)\n", Lmac, Umac, Paging);
        return STATUS_INVALID_IMAGE_FORMAT;
    }

    for (i = 0; i < Lmac; i++)
    {
        if (!IwlCopySection(Adapter, &Fw->Sections[i], &LmacAddr[i]))
            return STATUS_INSUFFICIENT_RESOURCES;
    }
    for (i = 0; i < Umac; i++)
    {
        if (!IwlCopySection(Adapter, &Fw->Sections[Lmac + 1 + i], &UmacAddr[i]))
            return STATUS_INSUFFICIENT_RESOURCES;
    }
    /* The image entries end here; the paging entries after them outlive ALIVE */
    Adapter->FwDramImageCount = Adapter->FwDramCount;
    for (i = 0; i < Paging; i++)
    {
        if (!IwlCopySection(Adapter, &Fw->Sections[Lmac + Umac + 2 + i], &PagingAddr[i]))
            return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(Adapter->PrphInfo.Va, Adapter->PrphInfo.Length);
    IwlBootPrphScratch(Adapter->PrphScratch.Va, Adapter->HwRev, IwlDmaAddress(&Adapter->RxFreeBd),
                       LmacAddr, Lmac, UmacAddr, Umac, PagingAddr, Paging);
    IwlBootContextInfo(Adapter->ContextInfo.Va,
                       IwlDmaAddress(&Adapter->PrphInfo), IwlDmaAddress(&Adapter->PrphScratch),
                       IwlDmaAddress(&Adapter->RxStatus),
                       IwlDmaAddress(&Adapter->PrphInfo) + PAGE_SIZE / 2,
                       IwlDmaAddress(&Adapter->PrphInfo) + 3 * PAGE_SIZE / 4,
                       IwlDmaAddress(&Adapter->CmdQueue.Tfds), IwlDmaAddress(&Adapter->RxUsedBd),
                       IwlLog2(IWL_CMD_QUEUE_SIZE) - 3, IwlLog2(IWL_RX_RING_SIZE));

    if (!IwlAllocDma(Adapter, &Adapter->ImlDma, Fw->ImlLength, FALSE))
        return STATUS_INSUFFICIENT_RESOURCES;
    RtlCopyMemory(Adapter->ImlDma.Va, Fw->Iml, Fw->ImlLength);

    IwlLogFwMap(Adapter, Lmac, Umac, Paging);
    DPRINT1("IWLBE: firmware image lmac %lu umac %lu paging %lu sections\n", Lmac, Umac, Paging);
    return STATUS_SUCCESS;
}

NTSTATUS
IwlKickFirmware(
    _In_ PIWL_ADAPTER Adapter)
{
    NTSTATUS Status;
    ULONG i;

    Status = IwlPrepareCardHw(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;

    IwlDisableInterrupts(Adapter);
    IwlWrite32(Adapter, CSR_UCODE_DRV_GP1_CLR, CSR_UCODE_SW_BIT_RFKILL | CSR_UCODE_DRV_GP1_CMD_BLOCKED);

    if (!Adapter->DeviceEnabled)
    {
        Status = IwlApmInit(Adapter);
        if (!NT_SUCCESS(Status))
            return Status;
    }

    IwlResetRx(Adapter);
    IwlResetTxRing(&Adapter->CmdQueue);
    Adapter->CmdQueue.Id = IWL_CMD_QUEUE;
    Adapter->CmdQueue.Ready = TRUE;

    /* The receive engine is the firmware's (pcie/rx.c iwl_pcie_gen2_rx_init: "We don't configure
     * the RFH. Restock will be done at alive, after firmware configured the RFH"): the host zeroes
     * the rings, hands them to the firmware through the peripheral scratch and the context
     * information (pcie/ctxt-info-v2.c:187-188, 267-268), writes no receive register and no free
     * entry and no write pointer before the kick; the free ring's entries and the first write
     * pointer go out on the ALIVE cause (pcie/rx.c iwl_pcie_rxmq_restock, called from the ALIVE
     * restock). The interrupt coalescing default is the host's, as in that init (pcie/rx.c:1192) */
    IwlWrite8(Adapter, CSR_INT_COALESCING, IWL_HOST_INT_TIMEOUT_DEF);
    IwlSetBits(Adapter, CSR_MAC_SHADOW_REG_CTRL, CSR_MAC_SHADOW_ALL);

    IwlFreeFirmwareDram(Adapter);
    IwlFreePnvmDram(Adapter);
    Status = IwlBuildContextInfo(Adapter);
    if (!NT_SUCCESS(Status))
        return Status;
    IwlLogRxMap(Adapter);
    /* the masks beside the reference's (iwlhw.h, CSR_INI_SET_MASK): the load mask goes out below,
     * the runtime one at IwlFirmwareAlive; the reference's load-time re-arm after FH_TX is FH_TX
     * alone (pcie/internal.h:1016-1017) */
    DPRINT1("IWLBE: masks: load 0x%08lx ini 0x%08lx fh-tx 0x%08lx runtime 0x%08lx\n",
            CSR_INT_LOAD_MASK, CSR_INI_SET_MASK, CSR_INT_BIT_FH_TX, CSR_INT_RUNTIME_MASK);

    KeMemoryBarrier();
    Adapter->FirmwareAlive = FALSE;
    Adapter->FirmwareDead = FALSE;
    IwlEnableInterrupts(Adapter, CSR_INT_LOAD_MASK);
    IwlWrite32(Adapter, CSR_CTXT_INFO_ADDR, (ULONG)IwlDmaAddress(&Adapter->ContextInfo));
    IwlWrite32(Adapter, CSR_CTXT_INFO_ADDR + 4, (ULONG)(IwlDmaAddress(&Adapter->ContextInfo) >> 32));
    IwlWrite32(Adapter, CSR_IML_DATA_ADDR, (ULONG)IwlDmaAddress(&Adapter->ImlDma));
    IwlWrite32(Adapter, CSR_IML_DATA_ADDR + 4, (ULONG)(IwlDmaAddress(&Adapter->ImlDma) >> 32));
    IwlWrite32(Adapter, CSR_IML_SIZE_ADDR, Adapter->Fw.ImlLength);
    IwlSetBits(Adapter, CSR_CTXT_INFO_BOOT_CTRL, CSR_AUTO_FUNC_BOOT_ENA);

    IwlWrite32(Adapter, CSR_FUNC_SCRATCH, CSR_FUNC_SCRATCH_INIT);

    Adapter->LastLoadCauses = 0;
    Adapter->LoadCausesSeen = 0;
    InterlockedExchange(&Adapter->IsrSeenCauses, 0);
    Adapter->RxClosedSeen = IwlLe16(Adapter->RxStatus.Va);
    Adapter->ErrorTableLmac[0] = 0;
    Adapter->ErrorTableLmac[1] = 0;
    Adapter->ErrorTableUmac = 0;
    InterlockedExchange(&Adapter->LoadTraceLines, 0);
    InterlockedExchange(&Adapter->RxTraceLines, 0);
    InterlockedExchange(&Adapter->RxRestockLines, 0);
    InterlockedExchange(&Adapter->RxAliasLines, 0);
    InterlockedExchange(&Adapter->RfhLines, 0);
    InterlockedExchange(&Adapter->RxFrameLines, 0);
    InterlockedExchange(&Adapter->IctTraceLines, 0);
    /* the first-interrupt record of the MSI-X vectors starts with the load (IwlMsixNoteFirst) */
    RtlZeroMemory(Adapter->MsixFirstFh, sizeof(Adapter->MsixFirstFh));
    RtlZeroMemory(Adapter->MsixFirstHw, sizeof(Adapter->MsixFirstHw));
    RtlZeroMemory(Adapter->MsixFirstInt, sizeof(Adapter->MsixFirstInt));
    RtlZeroMemory(Adapter->MsixFirstCauses, sizeof(Adapter->MsixFirstCauses));
    for (i = 0; i < IWL_MSIX_VECTORS_MAX; i++)
        InterlockedExchange(&Adapter->MsixFirstTaken[i], 0);
    Adapter->RfhSeen = 0xA5A5A5A5;
    Adapter->RxRestocked = FALSE;
    /* the first restock belongs to this load alone: the latch that hands it to one side
     * (IwlRestockRx, IwlRestockRxFromIsr) starts clear, or the ring the kick just zeroed is
     * never filled again and the firmware has no buffer for its ALIVE notification.  The reference
     * rebuilds the free list at every firmware load (pcie/rx.c:1081-1165 _iwl_pcie_rx_init, from
     * iwl_mvm_up), so its alive restock posts every buffer (pcie/rx.c:246-288
     * iwl_pcie_rxmq_restock, called at :2008-2015).  Measured on the BZ device: the restart after
     * an assert wrote 0 buffers against the first boot's 504, three times, and never came alive */
    InterlockedExchange(&Adapter->RxRestockTaken, 0);
    Adapter->RxRestockMs = 0;
    Adapter->RxWrptrValue = 0;
    InterlockedExchange(&Adapter->RxWrptrAgain, 0);
    Adapter->RxIntSeen = FALSE;
    Adapter->KickTick.QuadPart = KeQueryInterruptTime();
    Adapter->Loading = TRUE;
    KeMemoryBarrier();
    IwlSetBits(Adapter, CSR_GP_CNTRL, CSR_GP_CNTRL_BZ_ROM_START);
    return STATUS_SUCCESS;
}

VOID
IwlFirmwareAlive(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlFreeLoadedImage(Adapter);
    Adapter->Loading = FALSE;
    Adapter->FirmwareAlive = TRUE;
    IwlEnableInterrupts(Adapter, CSR_INT_RUNTIME_MASK);
}

NTSTATUS
IwlLoadPnvmDram(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_(Count) const IWL_SECTION *Chunks,
    _In_ ULONG Count)
{
    PUCHAR Scratch = Adapter->PrphScratch.Va;
    PUCHAR Desc = Adapter->PnvmDesc.Va;
    ULONG i, Total = 0;

    IwlFreePnvmDram(Adapter);
    RtlZeroMemory(Desc, Adapter->PnvmDesc.Length);
    for (i = 0; i < Count && i < IWL_PNVM_MAX_CHUNKS; i++)
    {
        if (!IwlAllocDma(Adapter, &Adapter->PnvmDram[i], Chunks[i].Length, FALSE))
        {
            IwlFreePnvmDram(Adapter);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        Adapter->PnvmDramCount++;
        RtlCopyMemory(Adapter->PnvmDram[i].Va, Chunks[i].Data, Chunks[i].Length);
        IwlPutLe64(Desc + 8 * i, IwlDmaAddress(&Adapter->PnvmDram[i]));
        Total += Chunks[i].Length;
    }

    IwlPutLe64(Scratch + IWL_PS_PNVM, IwlDmaAddress(&Adapter->PnvmDesc));
    IwlPutLe32(Scratch + IWL_PS_PNVM + 8, Total);
    KeMemoryBarrier();
    DPRINT1("IWLBE: PNVM %lu chunks, %lu bytes\n", Adapter->PnvmDramCount, Total);
    return STATUS_SUCCESS;
}

VOID
IwlArmNotification(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Group,
    _In_ UCHAR Command)
{
    Adapter->NotifGroup = Group;
    Adapter->NotifCommand = Command;
    Adapter->NotifLength = 0;
    KeClearEvent(&Adapter->NotifEvent);
    IwlWaitArm(&Adapter->Wait);
}

NTSTATUS
IwlWaitNotification(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG TimeoutMs)
{
    return IwlWaitNotificationEx(Adapter, TimeoutMs, TRUE);
}

NTSTATUS
IwlWaitNotificationEx(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG TimeoutMs,
    _In_ BOOLEAN Disarm)
{
    LARGE_INTEGER Timeout;
    NTSTATUS Status;

    Timeout.QuadPart = -(LONGLONG)TimeoutMs * 10000;
    Status = KeWaitForSingleObject(&Adapter->NotifEvent, Executive, KernelMode, FALSE, &Timeout);
    if (Disarm)
        InterlockedExchange(&Adapter->Wait.Armed, 0);
    /* a notification delivered before the error flag was set wins over it (iwlwait.h): the
     * dispatcher and the error path signal in the same worker pass */
    return IwlWaitOutcome(&Adapter->Wait, Status != STATUS_TIMEOUT, Adapter->FirmwareDead);
}

static
VOID
IwlSetTb(
    _Inout_ PUCHAR Tfd,
    _In_ ULONG Index,
    _In_ ULONGLONG Address,
    _In_ ULONG Length)
{
    PUCHAR Tb = Tfd + 2 + Index * IWL_TFD_TB_SIZE;

    IwlPutLe16(Tb, Length);
    IwlPutLe64(Tb + 2, Address);
}

/* The command versions the driver's structures were written for, by the (group, command) the image
 * declares them under (TLV 48; a legacy command under IWL_GRP_LONG). A command the image declares
 * with another version is not sent; one it does not declare goes out as before (the reference's
 * IWL_FW_CMD_VER_UNKNOWN default). */
static const struct
{
    UCHAR Group;
    UCHAR Command;
    UCHAR Version;
    PCSTR Name;
} IwlCommandVersions[] =
{
    { IWL_GRP_LONG, IWL_CMD_TX_ANT_CONFIGURATION, 1, "TX_ANT_CONFIGURATION" },
    { IWL_GRP_LONG, IWL_CMD_BT_CONFIG, 6, "BT_CONFIG" },
    { IWL_GRP_LONG, IWL_CMD_POWER_TABLE, 7, "POWER_TABLE" },
    { IWL_GRP_LONG, IWL_CMD_MCC_UPDATE, 1, "MCC_UPDATE" },
    { IWL_GRP_LONG, IWL_CMD_PHY_CONTEXT, 6, "PHY_CONTEXT" },
    { IWL_GRP_LONG, IWL_CMD_SCAN_CFG, 5, "SCAN_CFG" },
    { IWL_GRP_LONG, IWL_CMD_SCAN_REQ_UMAC, 18, "SCAN_REQ_UMAC" },
    { IWL_GRP_SYSTEM, IWL_CMD_SOC_CONFIGURATION, 2, "SOC_CONFIGURATION" },
    { IWL_GRP_SYSTEM, IWL_CMD_INIT_EXTENDED_CFG, 1, "INIT_EXTENDED_CFG" },
    { IWL_GRP_REGULATORY, IWL_CMD_NVM_ACCESS_COMPLETE, 1, "NVM_ACCESS_COMPLETE" },
    { IWL_GRP_MAC_CONF, IWL_CMD_SESSION_PROTECTION, 2, "SESSION_PROTECTION" },
    { IWL_GRP_MAC_CONF, IWL_CMD_MAC_CONFIG, 4, "MAC_CONFIG" },
    { IWL_GRP_MAC_CONF, IWL_CMD_LINK_CONFIG, 9, "LINK_CONFIG" },
    { IWL_GRP_MAC_CONF, IWL_CMD_STA_CONFIG, 3, "STA_CONFIG" },
    { IWL_GRP_MAC_CONF, IWL_CMD_STA_REMOVE, 1, "STA_REMOVE" },
    { IWL_GRP_DATA_PATH, IWL_CMD_SCD_QUEUE_CONFIG, 3, "SCD_QUEUE_CONFIG" },
    { IWL_GRP_LONG, IWL_CMD_TXPATH_FLUSH, 2, "TXPATH_FLUSH" },
};

static
BOOLEAN
IwlCommandVersionMatches(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Group,
    _In_ UCHAR Command)
{
    ULONG i;
    UCHAR Declared;

    for (i = 0; i < RTL_NUMBER_OF(IwlCommandVersions); i++)
    {
        if (IwlCommandVersions[i].Group != IWL_CMD_HEADER_GROUP(Group) || IwlCommandVersions[i].Command != Command)
            continue;
        Declared = IwlFirmwareCmdVer(&Adapter->Fw, Group, Command);
        if (Declared != IWL_FW_CMD_VER_UNKNOWN && Declared != IwlCommandVersions[i].Version)
        {
            DPRINT1("IWLBE: %s declared version %u, the driver's structure is version %u: not sent\n",
                    IwlCommandVersions[i].Name, Declared, IwlCommandVersions[i].Version);
            return FALSE;
        }
        break;
    }
    return TRUE;
}

/* The UMAC and the two LMAC error tables at the addresses ALIVE reported (IwlNoteAliveErrorTables),
 * IWL_ERR_TABLE_WORDS words each, read as the reference reads device memory (pcie/trans.c
 * iwl_trans_pcie_read_mem: HBUS_TARG_MEM_RADDR, then HBUS_TARG_MEM_RDAT) under one NIC-access hold
 * through the bus (iwlbe.bus_glue); a table with no address reads as all zeros.  FALSE when NIC
 * access was not granted: the words stay as the caller had them */
static
BOOLEAN
IwlReadFwErrorTables(
    _In_ PIWL_ADAPTER Adapter,
    _Out_writes_(IWL_ERR_TABLE_WORDS) ULONG *Umac,
    _Out_writes_(IWL_ERR_TABLE_WORDS) ULONG *Lmac1,
    _Out_writes_(IWL_ERR_TABLE_WORDS) ULONG *Lmac2)
{
    ULONG Addresses[3], i, w;
    IWL_BUS Bus;

    RtlZeroMemory(Umac, IWL_ERR_TABLE_WORDS * sizeof(ULONG));
    RtlZeroMemory(Lmac1, IWL_ERR_TABLE_WORDS * sizeof(ULONG));
    RtlZeroMemory(Lmac2, IWL_ERR_TABLE_WORDS * sizeof(ULONG));
    Addresses[0] = Adapter->ErrorTableUmac;
    Addresses[1] = Adapter->ErrorTableLmac[0];
    Addresses[2] = Adapter->ErrorTableLmac[1];
    IwlAdapterBus(&Bus, Adapter);
    if (!Bus.GrabNicAccess(Bus.Context))
        return FALSE;
    for (i = 0; i < RTL_NUMBER_OF(Addresses); i++)
    {
        if (!Addresses[i])
            continue;
        for (w = 0; w < IWL_ERR_TABLE_WORDS; w++)
        {
            IwlWrite32(Adapter, HBUS_TARG_MEM_RADDR, Addresses[i] + 4 * w);
            if (i == 0)
                Umac[w] = IwlRead32(Adapter, HBUS_TARG_MEM_RDAT);
            else if (i == 1)
                Lmac1[w] = IwlRead32(Adapter, HBUS_TARG_MEM_RDAT);
            else
                Lmac2[w] = IwlRead32(Adapter, HBUS_TARG_MEM_RDAT);
        }
    }
    Bus.ReleaseNicAccess(Bus.Context);
    return TRUE;
}

/* One line of an error table as the timeout and the error path log it: the name, the address, the
 * count of nonzero words and, when the count is not zero, the words themselves (a table of zeros
 * is one the firmware never wrote); an address of 0 is a table none reported */
static
VOID
IwlAppendFwErrorTable(
    _In_ PCSTR Prefix,
    _In_ PCSTR Name,
    _In_ ULONG Address,
    _In_reads_(IWL_ERR_TABLE_WORDS) const ULONG *Words)
{
    CHAR Text[384];
    ULONG Length = 0, w, Nonzero = 0;

    IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: ");
    IwlAppendText(Text, sizeof(Text), &Length, Prefix);
    IwlAppendText(Text, sizeof(Text), &Length, " ");
    IwlAppendText(Text, sizeof(Text), &Length, Name);
    if (!Address)
    {
        IwlAppendText(Text, sizeof(Text), &Length, ": none reported\n");
        DPRINT1("%s", Text);
        return;
    }
    IwlAppendText(Text, sizeof(Text), &Length, " @0x");
    IwlAppendHex(Text, sizeof(Text), &Length, Address, 8);
    for (w = 0; w < IWL_ERR_TABLE_WORDS; w++)
        if (Words[w])
            Nonzero++;
    IwlAppendText(Text, sizeof(Text), &Length, ": nonzero ");
    IwlAppendDec(Text, sizeof(Text), &Length, Nonzero);
    IwlAppendText(Text, sizeof(Text), &Length, " of ");
    IwlAppendDec(Text, sizeof(Text), &Length, IWL_ERR_TABLE_WORDS);
    if (Nonzero)
    {
        IwlAppendText(Text, sizeof(Text), &Length, ":");
        for (w = 0; w < IWL_ERR_TABLE_WORDS; w++)
        {
            IwlAppendText(Text, sizeof(Text), &Length, " ");
            IwlAppendHex(Text, sizeof(Text), &Length, Words[w], 8);
        }
    }
    DPRINT1("%s\n", Text);
}

/* The firmware marked dead: every later command is refused (IwlSendCommand) and the waiter of the
 * one in flight and the notification wait are released; the mark stays until the restart reloads the
 * firmware (IwlKickFirmware clears it).  A dead firmware gets no command, as the reference's
 * transport sends none once STATUS_TRANS_DEAD is set (pcie/trans.c iwl_trans_pcie_send_cmd).  A
 * restart is admitted against the policy and queued for the command thread (IwlQueueRestart); the
 * mark is taken once, and the return says whether a restart followed it */
static
BOOLEAN
IwlMarkFirmwareDead(
    _In_ PIWL_ADAPTER Adapter)
{
    if (Adapter->FirmwareDead)
        return FALSE;
    Adapter->FirmwareDead = TRUE;
    Adapter->Loading = FALSE;
    KeSetEvent(&Adapter->CommandDone, IO_NETWORK_INCREMENT, FALSE);
    KeSetEvent(&Adapter->NotifEvent, IO_NETWORK_INCREMENT, FALSE);
    IwlQueueRestart(Adapter);
    return Adapter->RestartQueued;
}

/* A restart against the policy (iwlrst.h) for a firmware that is dead: admitted, it is queued for
 * the command thread (mlme.c IwlCommandThread, IwlRestartFirmware); refused, the policy is exhausted
 * and the adapter stays down with one line, its scans and joins completing with failures until a
 * reset reloads the driver.  A restart that fails to boot the firmware comes back here */
VOID
IwlQueueRestart(
    _In_ PIWL_ADAPTER Adapter)
{
    BOOLEAN Admitted;

    NdisAcquireSpinLock(&Adapter->Lock);
    Admitted = IwlRestartAdmit(&Adapter->Restart, KeQueryInterruptTime() / 10000) != 0;
    Adapter->RestartQueued = Admitted;
    NdisReleaseSpinLock(&Adapter->Lock);
    if (Admitted)
        IwlWakeCommand(Adapter);
    else
        DPRINT1("IWLBE: %lu firmware restarts within %lu ms; the adapter stays down until reset\n",
                (ULONG)IWL_FW_RESTART_MAX, (ULONG)IWL_FW_RESTART_WINDOW_MS);
}

/* The interrupt causes the device shows now, acknowledged: both cause registers of the MSI-X mode and
 * CSR_INT written back as read, the worker's own acknowledgement (IwlWorkerThread), with the
 * service routine's record of causes dropped.  A restart (mlme.c IwlRestartFirmware) calls it after
 * the device is started again and before the kick, so a cause of the firmware that asserted, an error
 * one above all, does not reach the worker's first pass after the kick, where IwlReportError would
 * read it as the new firmware's */
VOID
IwlAcknowledgeCauses(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG Value;

    InterlockedExchange(&Adapter->PendingCauses, 0);
    if (!Adapter->Registers || !Adapter->DeviceEnabled)
        return;

    if (Adapter->MsixEnabled)
    {
        Value = IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD);
        if (Value != 0xFFFFFFFF && Value)
            IwlWrite32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD, Value);
        Value = IwlRead32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD);
        if (Value != 0xFFFFFFFF && Value)
            IwlWrite32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD, Value & IwlMsixFhAckMask());
    }
    Value = IwlRead32(Adapter, CSR_INT);
    if (Value != 0xFFFFFFFF && Value)
        IwlWrite32(Adapter, CSR_INT, Value);
}

/* A written error table: the firmware asserted (iwlerr.h IwlFwAssertDecode).  One line names the
 * assert as the reference's dump names it (fw/dump.c:126-131, :193-198: the UMAC's error id and
 * its last host command, the LMAC's error id), then the firmware is marked dead (IwlMarkFirmwareDead)
 * and the line ends with what follows: a restart, or the policy exhausted and the adapter down */
static
VOID
IwlFirmwareAsserted(
    _In_ PIWL_ADAPTER Adapter,
    _In_ const IWL_FW_ASSERT *Assert,
    _In_ PCSTR Reason)
{
    CHAR Text[384];
    ULONG Length = 0;
    BOOLEAN Restart;

    if (Adapter->FirmwareDead)
        return;

    Restart = IwlMarkFirmwareDead(Adapter);

    IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: firmware asserted, ");
    if (Assert->UmacValid)
    {
        IwlAppendText(Text, sizeof(Text), &Length, Assert->UmacName);
        IwlAppendText(Text, sizeof(Text), &Length, " (umac id 0x");
        IwlAppendHex(Text, sizeof(Text), &Length, Assert->UmacId, 8);
        IwlAppendText(Text, sizeof(Text), &Length, ", valid ");
        IwlAppendDec(Text, sizeof(Text), &Length, Assert->UmacValid);
        if (Assert->UmacCmdHeader)
        {
            IwlAppendText(Text, sizeof(Text), &Length, ", last cmd ");
            IwlAppendHex(Text, sizeof(Text), &Length, IwlFwErrCmdGroup(Assert->UmacCmdHeader), 2);
            IwlAppendText(Text, sizeof(Text), &Length, ":");
            IwlAppendHex(Text, sizeof(Text), &Length, IwlFwErrCmdId(Assert->UmacCmdHeader), 2);
            IwlAppendText(Text, sizeof(Text), &Length, " seq 0x");
            IwlAppendHex(Text, sizeof(Text), &Length, IwlFwErrCmdSequence(Assert->UmacCmdHeader), 4);
        }
        IwlAppendText(Text, sizeof(Text), &Length, ")");
    }
    if (Assert->LmacValid)
    {
        IwlAppendText(Text, sizeof(Text), &Length, Assert->UmacValid ? "; lmac1 " : "");
        IwlAppendText(Text, sizeof(Text), &Length, Assert->LmacName);
        IwlAppendText(Text, sizeof(Text), &Length, Assert->UmacValid ? " (id 0x" : " (lmac1 id 0x");
        IwlAppendHex(Text, sizeof(Text), &Length, Assert->LmacId, 8);
        IwlAppendText(Text, sizeof(Text), &Length, ", valid ");
        IwlAppendDec(Text, sizeof(Text), &Length, Assert->LmacValid);
        IwlAppendText(Text, sizeof(Text), &Length, ")");
    }
    if (!Assert->UmacValid && !Assert->LmacValid)
        IwlAppendText(Text, sizeof(Text), &Length, "an error table written");
    IwlAppendText(Text, sizeof(Text), &Length, Restart ? "; the firmware is restarted (" : "; the adapter stays down until reset (");
    IwlAppendText(Text, sizeof(Text), &Length, Reason);
    IwlAppendText(Text, sizeof(Text), &Length, ")\n");
    DPRINT1("%s", Text);
}

/* At the timeout of a command (IwlSendCommand), the state right then, in the waiter's thread: the
 * two MSI-X cause registers raw (a read acknowledges nothing), CSR_INT, the cause sets the service
 * routine took since the kick (isr-seen, the load line's word), the receive status word with the
 * closed count, the worker's read cursor and the frames closed and not yet consumed, the frame
 * log's count since the kick and the used entry at the read cursor; then the UMAC and LMAC 1 error
 * tables at the addresses ALIVE reported (IwlNoteAliveErrorTables), each with its count of nonzero
 * words and, when the count is not zero, the words themselves (a table of zeros is one the firmware
 * never wrote), read as IwlReadFwErrorTables reads them.  Returns TRUE when a table was written:
 * the firmware asserted while the command was in flight, and the driver marks it dead */
static
BOOLEAN
IwlLogCommandTimeout(
    _In_ PIWL_ADAPTER Adapter)
{
    static const PCSTR Names[2] = { "umac", "lmac1" };
    ULONG Umac[IWL_ERR_TABLE_WORDS], Lmac1[IWL_ERR_TABLE_WORDS], Lmac2[IWL_ERR_TABLE_WORDS];
    ULONG Addresses[2], Closed, Read, Pending, Used0 = 0;
    IWL_FW_ASSERT Assert;
    BOOLEAN Asserted;

    Closed = IwlLe16(Adapter->RxStatus.Va);
    Read = Adapter->RxRead;
    Pending = (Closed - Read) & (IWL_RX_RING_SIZE - 1);
    if (Pending > IWL_RX_RING_SIZE / 2)
        Pending = 0;
    if (Adapter->RxUsedBd.Va)
        Used0 = IwlLe32((PUCHAR)Adapter->RxUsedBd.Va + Read * IWL_RX_USED_BD_SIZE);
    DPRINT1("IWLBE: cmd timeout state %lu ms: hw 0x%08lx fh 0x%08lx int 0x%08lx isr-seen 0x%08lx "
            "stts 0x%04lx closed %lu read %lu pending %lu used 0x%08lx frames %lu\n",
            IwlMillisecondsSince(Adapter, Adapter->KickTick),
            IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD), IwlRead32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD),
            IwlRead32(Adapter, CSR_INT), (ULONG)Adapter->IsrSeenCauses, (ULONG)IwlLe16(Adapter->RxStatus.Va),
            Closed, Read, Pending, Used0, (ULONG)InterlockedCompareExchange(&Adapter->RxFrameLines, 0, 0));

    Addresses[0] = Adapter->ErrorTableUmac;
    Addresses[1] = Adapter->ErrorTableLmac[0];
    if (!IwlReadFwErrorTables(Adapter, Umac, Lmac1, Lmac2))
        DPRINT1("IWLBE: cmd timeout err table: NIC access not granted\n");
    IwlAppendFwErrorTable("cmd timeout err table", Names[0], Addresses[0], Umac);
    IwlAppendFwErrorTable("cmd timeout err table", Names[1], Addresses[1], Lmac1);

    Asserted = IwlFwAssertDecode(Umac, IWL_ERR_TABLE_WORDS, Lmac1, IWL_ERR_TABLE_WORDS, &Assert) != 0;
    if (Asserted)
        IwlFirmwareAsserted(Adapter, &Assert, "command timeout");
    return Asserted;
}

#define IWL_PAYLOAD_LINE_BYTES         16           /* the bytes a payload line of the log carries */

/* The context commands of a join in the log with their bytes as they went out, after the command
 * header: sixteen a line from the first byte, `IWLBE: cmd payload <group>:<id> +<offset>: ...`, so
 * the next log can be compared with the reference's command byte for byte (the host test iwlbe.join
 * prints the same lines for the same commands) */
static
VOID
IwlLogCommandPayload(
    _In_ UCHAR Group,
    _In_ UCHAR Command,
    _In_reads_bytes_(Length) const UCHAR *Data,
    _In_ ULONG Length)
{
    static const CHAR Hex[] = "0123456789abcdef";
    CHAR Line[IWL_PAYLOAD_LINE_BYTES * 3 + 1];
    ULONG Offset, i, n;

    for (Offset = 0; Offset < Length; Offset += IWL_PAYLOAD_LINE_BYTES)
    {
        n = min(IWL_PAYLOAD_LINE_BYTES, Length - Offset);
        for (i = 0; i < n; i++)
        {
            Line[i * 3] = Hex[Data[Offset + i] >> 4];
            Line[i * 3 + 1] = Hex[Data[Offset + i] & 0x0F];
            Line[i * 3 + 2] = ' ';
        }
        Line[n * 3] = 0;
        DPRINT1("IWLBE: cmd payload %02x:%02x +%03lu: %s\n", Group, Command, Offset, Line);
    }
}

/* the commands whose payload goes to the log: the PHY context, and of the MAC configuration group the
 * MAC context, the link, the station and the session protection */
static
BOOLEAN
IwlCommandPayloadLogged(
    _In_ UCHAR Group,
    _In_ UCHAR Command)
{
    if (Group == IWL_GRP_LEGACY)
        return Command == IWL_CMD_PHY_CONTEXT;
    return Group == IWL_GRP_MAC_CONF &&
           (Command == IWL_CMD_MAC_CONFIG || Command == IWL_CMD_LINK_CONFIG ||
            Command == IWL_CMD_STA_CONFIG || Command == IWL_CMD_SESSION_PROTECTION);
}

NTSTATUS
IwlSendCommand(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Group,
    _In_ UCHAR Command,
    _In_reads_bytes_opt_(Length) const VOID *Data,
    _In_ ULONG Length,
    _Out_writes_bytes_opt_(ResponseLength) PVOID Response,
    _In_ ULONG ResponseLength,
    _Out_opt_ PULONG Returned)
{
    PIWL_TXQ Queue = &Adapter->CmdQueue;
    LARGE_INTEGER Timeout;
    ULONG Slot, Total;
    ULONGLONG Address;
    PUCHAR Buffer, Tfd;
    NTSTATUS Status;

    if (Returned)
        *Returned = 0;
    if (IWL_CMD_HEADER_WIDE + Length > IWL_CMD_BUFFER_SIZE)
        return STATUS_INVALID_PARAMETER;
    if (!IwlCommandVersionMatches(Adapter, Group, Command))
        return STATUS_NOT_SUPPORTED;

    KeWaitForSingleObject(&Adapter->CommandLock, Executive, KernelMode, FALSE, NULL);
    if (!Queue->Ready || Adapter->FirmwareDead || !Adapter->Registers)
    {
        KeReleaseMutex(&Adapter->CommandLock, FALSE);
        return STATUS_DEVICE_NOT_READY;
    }

    Slot = Queue->Write & (IWL_CMD_QUEUE_SIZE - 1);
    Buffer = (PUCHAR)Adapter->CmdBuffers.Va + (Queue->Write % IWL_CMD_BUFFERS) * IWL_CMD_BUFFER_SIZE;
    Address = IwlDmaAddress(&Adapter->CmdBuffers) + (Queue->Write % IWL_CMD_BUFFERS) * IWL_CMD_BUFFER_SIZE;
    Total = IWL_CMD_HEADER_WIDE + Length;

    Buffer[0] = Command;
    Buffer[1] = IWL_CMD_HEADER_GROUP(Group);
    IwlPutLe16(Buffer + 2, IWL_CMD_SEQ(IWL_CMD_QUEUE, Slot));
    IwlPutLe16(Buffer + 4, Length);
    Buffer[6] = 0;
    Buffer[7] = 0;
    if (Length)
        RtlCopyMemory(Buffer + IWL_CMD_HEADER_WIDE, Data, Length);

    Tfd = (PUCHAR)Queue->Tfds.Va + Slot * IWL_TFD_SIZE;
    RtlZeroMemory(Tfd, IWL_TFD_SIZE);
    if (Total > IWL_FIRST_TB_SIZE)
    {
        IwlSetTb(Tfd, 0, Address, IWL_FIRST_TB_SIZE);
        IwlSetTb(Tfd, 1, Address + IWL_FIRST_TB_SIZE, Total - IWL_FIRST_TB_SIZE);
        IwlPutLe16(Tfd, 2);
    }
    else
    {
        IwlSetTb(Tfd, 0, Address, Total);
        IwlPutLe16(Tfd, 1);
    }

    Adapter->CommandSequence = IWL_CMD_SEQ(IWL_CMD_QUEUE, Slot);
    Adapter->CommandResponse = Response;
    Adapter->CommandResponseLength = Response ? ResponseLength : 0;
    Adapter->CommandReturned = 0;
    KeClearEvent(&Adapter->CommandDone);
    InterlockedExchange(&Adapter->CommandWaiting, 1);

    Queue->Write++;
    KeMemoryBarrier();
    IwlWrite32(Adapter, HBUS_TARG_WRPTR, Queue->Write | ((ULONG)IWL_CMD_QUEUE << 16));

    /* the command as it went out: the group and id of the header (a legacy command under group 1),
     * the payload length, the sequence, and the send's own flags: 1 a response buffer is wanted,
     * 2 the command spans two TFD buffers (longer than the first IWL_FIRST_TB_SIZE bytes) */
    DPRINT1("IWLBE: cmd sent %02x:%02x len %lu seq 0x%04x flags %lu\n",
            Buffer[1], Buffer[0], Length, Adapter->CommandSequence,
            (ULONG)((Response ? 1 : 0) | (Total > IWL_FIRST_TB_SIZE ? 2 : 0)));
    if (Length && IwlCommandPayloadLogged(Group, Command))
        IwlLogCommandPayload(Buffer[1], Buffer[0], (const UCHAR *)Data, Length);

    Timeout.QuadPart = -(LONGLONG)IWL_CMD_TIMEOUT_MS * 10000;
    Status = KeWaitForSingleObject(&Adapter->CommandDone, Executive, KernelMode, FALSE, &Timeout);
    if (Adapter->FirmwareDead)
    {
        InterlockedExchange(&Adapter->CommandWaiting, 0);
        Status = STATUS_DEVICE_HARDWARE_ERROR;
    }
    else if (InterlockedExchange(&Adapter->CommandWaiting, 0) != 0 || Status == STATUS_TIMEOUT)
    {
        /* the header's group and id, as the `cmd sent` line of the same command has them */
        DPRINT1("IWLBE: command %02x:%02x timed out\n", Buffer[1], Buffer[0]);
        Status = IwlLogCommandTimeout(Adapter) ? STATUS_DEVICE_HARDWARE_ERROR : STATUS_IO_TIMEOUT;
    }
    else
    {
        Status = STATUS_SUCCESS;
        if (Returned)
            *Returned = Adapter->CommandReturned;
    }
    Adapter->CommandResponse = NULL;
    KeReleaseMutex(&Adapter->CommandLock, FALSE);
    return Status;
}

static
VOID
IwlCompleteCommand(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Command,
    _In_ UCHAR Group,
    _In_ USHORT Sequence,
    _In_reads_bytes_(Length) const UCHAR *Payload,
    _In_ ULONG Length)
{
    PIWL_TXQ Queue = &Adapter->CmdQueue;

    if (!Adapter->CommandWaiting || Sequence != Adapter->CommandSequence)
        return;

    /* the reply as it came back: the header's group and id, the sequence, the payload length and,
     * when there is a payload, its first byte (the low byte of the first word, where the commands
     * that answer with struct iwl_cmd_response of fw/api/cmdhdr.h put their status) */
    if (Length)
        DPRINT1("IWLBE: cmd reply %02x:%02x seq 0x%04x len %lu status 0x%02x\n",
                Group, Command, Sequence, Length, Payload[0]);
    else
        DPRINT1("IWLBE: cmd reply %02x:%02x seq 0x%04x len 0 status none\n", Group, Command, Sequence);

    if (Adapter->CommandResponse)
    {
        Adapter->CommandReturned = min(Length, Adapter->CommandResponseLength);
        RtlCopyMemory(Adapter->CommandResponse, Payload, Adapter->CommandReturned);
    }
    Queue->Read = Queue->Write;
    InterlockedExchange(&Adapter->CommandWaiting, 0);
    KeSetEvent(&Adapter->CommandDone, IO_NETWORK_INCREMENT, FALSE);
}

NTSTATUS
IwlAllocateTxQueue(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue,
    _In_ UCHAR Tid)
{
    UCHAR Cmd[IWL_SCD_CMD_SIZE], Resp[IWL_SCD_RESP_SIZE];
    ULONG Returned;
    NTSTATUS Status;

    NdisAcquireSpinLock(&Adapter->TxLock);
    Queue->Ready = FALSE;
    IwlResetTxRing(Queue);
    NdisReleaseSpinLock(&Adapter->TxLock);

    RtlZeroMemory(Cmd, sizeof(Cmd));
    IwlPutLe32(Cmd + 0, IWL_SCD_ADD);
    IwlPutLe32(Cmd + 4, IWL_BIT(IWL_STA_ID_AP));
    Cmd[8] = Tid;
    IwlPutLe32(Cmd + 12, 0);
    IwlPutLe32(Cmd + 16, IwlLog2(Queue->Size) - 3);
    IwlPutLe64(Cmd + 20, IwlDmaAddress(&Queue->ByteCounts));
    IwlPutLe64(Cmd + 28, IwlDmaAddress(&Queue->Tfds));

    Status = IwlSendCommand(Adapter, IWL_GRP_DATA_PATH, IWL_CMD_SCD_QUEUE_CONFIG, Cmd, sizeof(Cmd),
                            Resp, sizeof(Resp), &Returned);
    if (!NT_SUCCESS(Status))
        return Status;
    if (Returned < sizeof(Resp))
        return STATUS_DEVICE_PROTOCOL_ERROR;

    NdisAcquireSpinLock(&Adapter->TxLock);
    Queue->Id = IwlLe16(Resp);
    Queue->Write = IwlLe16(Resp + 4);
    Queue->Read = Queue->Write;
    Queue->Ready = TRUE;
    NdisReleaseSpinLock(&Adapter->TxLock);
    DPRINT1("IWLBE: TID %u uses queue %u\n", Tid, Queue->Id);
    return STATUS_SUCCESS;
}

VOID
IwlReleaseTxQueue(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue,
    _In_ UCHAR Tid,
    _In_ BOOLEAN TellFirmware)
{
    UCHAR Cmd[IWL_SCD_CMD_SIZE];
    BOOLEAN WasReady;

    NdisAcquireSpinLock(&Adapter->TxLock);
    WasReady = Queue->Ready;
    Queue->Ready = FALSE;
    NdisReleaseSpinLock(&Adapter->TxLock);

    if (!WasReady || !TellFirmware)
        return;

    RtlZeroMemory(Cmd, sizeof(Cmd));
    IwlPutLe32(Cmd + 0, IWL_SCD_REMOVE);
    IwlPutLe32(Cmd + 4, IWL_BIT(IWL_STA_ID_AP));
    Cmd[8] = Tid;
    IwlSendCommand(Adapter, IWL_GRP_DATA_PATH, IWL_CMD_SCD_QUEUE_CONFIG, Cmd, sizeof(Cmd), NULL, 0, NULL);
}

NTSTATUS
IwlQueueFrame(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue,
    _In_reads_bytes_(HeaderLength) const UCHAR *Header,
    _In_ ULONG HeaderLength,
    _In_reads_bytes_(PayloadLength) const UCHAR *Payload,
    _In_ ULONG PayloadLength,
    _In_ ULONG RateFlags,
    _In_ ULONG TxFlags)
{
    ULONG Slot, Index, PayloadOffset, Tbs, Filled, Length = HeaderLength + PayloadLength;
    ULONGLONG Address;
    PUCHAR Buffer, Tfd;

    if (IWL_TX_CMD_HEADER + IWL_TX_CMD_SIZE + 4 + Length > IWL_TXQ_BUFFER_SIZE)
        return STATUS_INVALID_PARAMETER;

    NdisAcquireSpinLock(&Adapter->TxLock);
    if (!Queue->Ready || !Adapter->FirmwareAlive)
    {
        NdisReleaseSpinLock(&Adapter->TxLock);
        return STATUS_DEVICE_NOT_READY;
    }
    if ((USHORT)(Queue->Write - Queue->Read) >= IWL_TXQ_BUFFERS)
    {
        NdisReleaseSpinLock(&Adapter->TxLock);
        return STATUS_DEVICE_BUSY;
    }

    Slot = Queue->Write & (Queue->Size - 1);
    Index = Queue->Write % IWL_TXQ_BUFFERS;
    Buffer = (PUCHAR)Queue->Buffers.Va + Index * IWL_TXQ_BUFFER_SIZE;
    Address = IwlDmaAddress(&Queue->Buffers) + Index * IWL_TXQ_BUFFER_SIZE;

    RtlZeroMemory(Buffer, IWL_TX_CMD_HEADER + IWL_TX_CMD_SIZE);
    Buffer[0] = IWL_CMD_TX;
    Buffer[1] = 0;
    IwlPutLe16(Buffer + 2, IWL_CMD_SEQ(Queue->Id, Slot));
    /* the TX command as iwlsec.h builds it: the length, the caller's flags (ENCRYPT_DIS on every
     * frame, the firmware encrypts nothing), the offload assist and the rate; the PN word, the
     * timestamp and the reserved word zero */
    IwlTxCmdBuild(Buffer + IWL_TX_CMD_HEADER, IWL_TX_CMD_SIZE, (USHORT)Length, HeaderLength, RateFlags, TxFlags);

    RtlCopyMemory(Buffer + IWL_TX_CMD_HEADER + IWL_TX_CMD_SIZE, Header, HeaderLength);
    PayloadOffset = (IWL_TX_CMD_HEADER + IWL_TX_CMD_SIZE + HeaderLength + 3) & ~3UL;
    if (PayloadLength)
        RtlCopyMemory(Buffer + PayloadOffset, Payload, PayloadLength);

    Tfd = (PUCHAR)Queue->Tfds.Va + Slot * IWL_TFD_SIZE;
    RtlZeroMemory(Tfd, IWL_TFD_SIZE);
    IwlSetTb(Tfd, 0, Address, IWL_FIRST_TB_SIZE);
    IwlSetTb(Tfd, 1, Address + IWL_FIRST_TB_SIZE, PayloadOffset - IWL_FIRST_TB_SIZE);
    Tbs = 2;
    if (PayloadLength)
        IwlSetTb(Tfd, Tbs++, Address + PayloadOffset, PayloadLength);
    IwlPutLe16(Tfd, Tbs);

    Filled = 2 + Tbs * IWL_TFD_TB_SIZE;
    IwlPutLe16((PUCHAR)Queue->ByteCounts.Va + 2 * Slot, Length | ((((Filled + 63) / 64) - 1) << 14));

    Queue->Write++;
    KeMemoryBarrier();
    IwlWrite32(Adapter, HBUS_TARG_WRPTR, Queue->Write | ((ULONG)Queue->Id << 16));
    NdisReleaseSpinLock(&Adapter->TxLock);
    return STATUS_SUCCESS;
}

VOID
IwlReclaimTx(
    _In_ PIWL_ADAPTER Adapter,
    _In_ USHORT QueueId,
    _In_ USHORT Ssn)
{
    PIWL_TXQ Queues[2] = { &Adapter->MgmtQueue, &Adapter->DataQueue };
    PIWL_TXQ Queue;
    ULONG i;

    NdisAcquireSpinLock(&Adapter->TxLock);
    for (i = 0; i < RTL_NUMBER_OF(Queues); i++)
    {
        Queue = Queues[i];
        if (!Queue->Ready || Queue->Id != QueueId)
            continue;
        while ((Queue->Read & (Queue->Size - 1)) != (Ssn & (Queue->Size - 1)) && Queue->Read != Queue->Write)
            Queue->Read++;
    }
    NdisReleaseSpinLock(&Adapter->TxLock);
}

static
VOID
IwlDispatchPacket(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PUCHAR Packet,
    _In_ ULONG Available)
{
    ULONG Length, PayloadLength;
    UCHAR Command, Group;
    USHORT Sequence;
    PUCHAR Payload;

    if (Available < 8)
        return;

    Length = IwlLe32(Packet) & IWL_RX_FRAME_SIZE_MASK;
    if (IwlLe32(Packet) == IWL_RX_FRAME_INVALID || Length < 4 || Length + 4 > Available)
        return;

    Command = Packet[4];
    Group = Packet[5];
    Sequence = IwlLe16(Packet + 6);
    Payload = Packet + 8;
    PayloadLength = Length - 4;

    /* a legacy notification is matched under group 0 and under the long group 1, as the reference's waiter
     * does (fw/notif-wait.c:44-49: w->cmds[i] == rec_id || DEF_ID(w->cmds[i]) == rec_id) */
    if (InterlockedCompareExchange(&Adapter->Wait.Armed, 0, 0) && Command == Adapter->NotifCommand &&
        (Group == Adapter->NotifGroup ||
         (Adapter->NotifGroup == IWL_GRP_LEGACY && Group == IWL_CMD_HEADER_GROUP(IWL_GRP_LEGACY))))
    {
        Adapter->NotifLength = min(PayloadLength, IWL_NOTIF_MAX);
        RtlCopyMemory(Adapter->NotifData, Payload, Adapter->NotifLength);
        IwlWaitDeliver(&Adapter->Wait);
        KeSetEvent(&Adapter->NotifEvent, IO_NETWORK_INCREMENT, FALSE);
    }

    if (!(Sequence & IWL_SEQ_RX_FRAME) && ((Sequence >> 8) & 0x1F) == IWL_CMD_QUEUE &&
        !(Group == IWL_GRP_LEGACY && Command == IWL_CMD_TX))
    {
        IwlCompleteCommand(Adapter, Command, Group, Sequence, Payload, PayloadLength);
        return;
    }

    IwlHandlePacket(Adapter, Packet, Length + 4);
}

/* The frames a load dispatches, as the device wrote them (IwlServiceRx): the first IWL_RX_FRAME_LINES
 * with the used entry's slot, id and flag byte and the first IWL_RX_FRAME_BYTES of the buffer with
 * the frame header the dispatcher reads (the length word raw, the command, the group and the
 * sequence), taken here at dispatch before any handling; every frame up to IWL_RX_FRAME_COMPACT_LINES
 * with one compact line of those header words alone, so the notifications after the init commands
 * (INIT_COMPLETE, calibrations, an error) and any stray reply become visible; nothing after.  The
 * first frame, the alive notification, goes out whole: the rest of it follows in lines of the same
 * width (`+N` the offset) up to the frame's length as the dispatcher takes it, so the PNVM chunk
 * addresses and the other fields are in the log.  The alive wait's sampler cannot show them: it
 * indexes the used ring from RxRead onward, which the worker has already advanced past the frames it
 * dispatched */
static
VOID
IwlLogRxFrame(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Slot,
    _In_ ULONG Vid,
    _In_ ULONG Flag)
{
    const UCHAR *Packet = Adapter->RbVa[Vid - 1];
    CHAR Text[320];
    ULONG i, Length, Lines, Bytes, Offset, FrameBytes;

    if (!Packet)
        return;
    Lines = (ULONG)InterlockedIncrement(&Adapter->RxFrameLines);
    if (Lines > IWL_RX_FRAME_COMPACT_LINES)
        return;
    Bytes = Lines <= IWL_RX_FRAME_LINES ? IWL_RX_FRAME_BYTES : 0;
    Length = 0;
    IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: rx frame ");
    IwlAppendDec(Text, sizeof(Text), &Length, Lines);
    IwlAppendText(Text, sizeof(Text), &Length, " ");
    IwlAppendDec(Text, sizeof(Text), &Length, IwlMillisecondsSince(Adapter, Adapter->KickTick));
    IwlAppendText(Text, sizeof(Text), &Length, " ms:");
    if (Bytes)
    {
        IwlAppendText(Text, sizeof(Text), &Length, " slot ");
        IwlAppendDec(Text, sizeof(Text), &Length, Slot);
        IwlAppendText(Text, sizeof(Text), &Length, " id ");
        IwlAppendDec(Text, sizeof(Text), &Length, Vid);
        IwlAppendText(Text, sizeof(Text), &Length, " flag 0x");
        IwlAppendHex(Text, sizeof(Text), &Length, Flag, 2);
    }
    IwlAppendText(Text, sizeof(Text), &Length, " len 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, IwlLe32(Packet), 8);
    IwlAppendText(Text, sizeof(Text), &Length, " cmd 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, Packet[4], 2);
    IwlAppendText(Text, sizeof(Text), &Length, " grp 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, Packet[5], 2);
    IwlAppendText(Text, sizeof(Text), &Length, " seq 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, IwlLe16(Packet + 6), 4);
    if (Bytes)
    {
        IwlAppendText(Text, sizeof(Text), &Length, ":");
        for (i = 0; i < Bytes; i++)
        {
            IwlAppendText(Text, sizeof(Text), &Length, " ");
            IwlAppendHex(Text, sizeof(Text), &Length, Packet[i], 2);
        }
    }
    DPRINT1("%s\n", Text);

    /* the rest of the first frame, the alive notification (command 0x01), in lines of the same
     * width up to the frame's length as the dispatcher takes it (IwlDispatchPacket): the length
     * word under its mask plus the word's own four bytes; an invalid or short word leaves the first
     * line alone, the buffer is the bound */
    if (Lines == 1)
    {
        FrameBytes = IwlLe32(Packet) & IWL_RX_FRAME_SIZE_MASK;
        if (IwlLe32(Packet) != IWL_RX_FRAME_INVALID && FrameBytes >= 4 && FrameBytes + 4 <= IWL_RB_SIZE)
        {
            FrameBytes += 4;
            for (Offset = Bytes; Offset < FrameBytes; Offset += Bytes)
            {
                Length = 0;
                IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: rx frame ");
                IwlAppendDec(Text, sizeof(Text), &Length, Lines);
                IwlAppendText(Text, sizeof(Text), &Length, " +");
                IwlAppendDec(Text, sizeof(Text), &Length, Offset);
                IwlAppendText(Text, sizeof(Text), &Length, ":");
                for (i = Offset; i < Offset + Bytes && i < FrameBytes; i++)
                {
                    IwlAppendText(Text, sizeof(Text), &Length, " ");
                    IwlAppendHex(Text, sizeof(Text), &Length, Packet[i], 2);
                }
                DPRINT1("%s\n", Text);
            }
        }
    }
}

static
VOID
IwlServiceRx(
    _In_ PIWL_ADAPTER Adapter)
{
    PUCHAR Used = Adapter->RxUsedBd.Va, Free = Adapter->RxFreeBd.Va;
    ULONG Closed, Vid, Slot, Flag, Posted = 0;
    BOOLEAN Fragment;

    /* the closed counter as the reference reads it for this family: the whole status word, the
     * 0xfff mask being the older families' (pcie/internal.h iwl_get_closed_rb_stts, 205-217), then
     * the ring's mask (pcie/rx.c iwl_pcie_rx_handle, 1520-1528).  A ring of 8192 needs all 16
     * bits: with the counter cut to 12 the read pointer ran past it every 4096 frames and the
     * service walked the ring's unwritten entries */
    Closed = IwlLe16(Adapter->RxStatus.Va) & (IWL_RX_RING_SIZE - 1);
    KeMemoryBarrier();
    IwlWorkerPhase(Adapter, IWL_WORKER_SERVICE);

    while (Adapter->RxRead != Closed)
    {
        Slot = Adapter->RxRead;
        Vid = IwlLe16(Used + Slot * IWL_RX_USED_BD_SIZE);
        Flag = Used[Slot * IWL_RX_USED_BD_SIZE + 2];
        Fragment = (Flag & IWL_RX_CD_FRAGMENTED) != 0;

        /* the reference stops at an entry without a buffer and takes it again at the next pass
         * (pcie/rx.c iwl_pcie_get_rxb, 1484-1487): it never walks on through the ring */
        if (Vid == 0 || Vid > IWL_RX_POSTED)
        {
            if ((Adapter->RxInvalid++ % 1024) == 0)
                DPRINT1("IWLBE: invalid receive buffer id %lu at slot %lu (read %lu, closed %lu, %lu so far); "
                        "the entry is taken again at the next interrupt\n",
                        Vid, Slot, Adapter->RxRead, Closed, Adapter->RxInvalid);
            break;
        }

        Adapter->RxRead = (Slot + 1) & (IWL_RX_RING_SIZE - 1);

        if (Fragment || Adapter->RxSkipFragment)
            Adapter->RxSkipFragment = Fragment;
        else
        {
            IwlLogRxFrame(Adapter, Slot, Vid, Flag);
            IwlWorkerPhase(Adapter, IWL_WORKER_DISPATCH);
            IwlDispatchPacket(Adapter, Adapter->RbVa[Vid - 1], IWL_RB_SIZE);
        }

        IwlPutLe16(Free + Adapter->RxWrite * IWL_RX_FREE_BD_SIZE, Vid);
        IwlPutLe64(Free + Adapter->RxWrite * IWL_RX_FREE_BD_SIZE + 8, Adapter->RbPa[Vid - 1]);
        Adapter->RxWrite = (Adapter->RxWrite + 1) & (IWL_RX_RING_SIZE - 1);
        Posted++;
    }

    if (Posted && Adapter->FirmwareAlive)
    {
        IwlWorkerPhase(Adapter, IWL_WORKER_RESTACK);
        IwlRestockRx(Adapter);
    }
}

/* The first restock goes out from the service routine when the ALIVE cause arrives, as the
 * reference posts the pointer in its interrupt thread (pcie/rx.c:2006-2015): the free ring's
 * entries and the pointer, nothing else - no lock, no peripheral access and no print at device
 * level.  Whoever takes the first restock fills the ring (InterlockedCompareExchange); the other
 * side then writes the pointer alone.  The worker's IwlRestockRx logs the state afterwards */
static
VOID
IwlRestockRxFromIsr(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i, Written;

    if (!Adapter->Loading || !Adapter->RxFreeBd.Va)
        return;
    if (!Adapter->RxRestocked && InterlockedCompareExchange(&Adapter->RxRestockTaken, 1, 0) == 0)
    {
        for (i = 0; i < IWL_RX_POSTED; i++)
        {
            IwlPutLe16((PUCHAR)Adapter->RxFreeBd.Va + Adapter->RxWrite * IWL_RX_FREE_BD_SIZE, i + 1);
            IwlPutLe64((PUCHAR)Adapter->RxFreeBd.Va + Adapter->RxWrite * IWL_RX_FREE_BD_SIZE + 8, Adapter->RbPa[i]);
            Adapter->RxWrite = (Adapter->RxWrite + 1) & (IWL_RX_RING_SIZE - 1);
        }
        Written = (Adapter->RxWrite & ~7UL) | IWL_RX_QUEUE_WRPTR(0);
        Adapter->RxWrptrValue = Written;
        Adapter->RxRestockMs = IwlMillisecondsSince(Adapter, Adapter->KickTick);
        KeMemoryBarrier();
        IwlWrite32(Adapter, HBUS_TARG_WRPTR, Written);
        Adapter->RxRestocked = TRUE;
    }
}

/* The two MSI-X mask registers with every cause set, what the service routine and the NDIS
 * disable handler leave (IwlDisableInterrupts writes the same words); the worker re-arms the
 * phase's sets (IwlEnableInterrupts) */
static
VOID
IwlMsixMask(
    _In_ PIWL_ADAPTER Adapter)
{
    IwlWrite32(Adapter, CSR_MSIX_FH_INT_MASK_AD, 0xFFFFFFFF);
    IwlWrite32(Adapter, CSR_MSIX_HW_INT_MASK_AD, 0xFFFFFFFF);
}

/* The first interrupt on a vector, taken once: the words as read are stored, then the interlocked
 * exchange publishes them (2 = printed by the worker, IwlLogMsixFirst); nothing is printed at
 * device level */
static
VOID
IwlMsixNoteFirst(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG MessageId,
    _In_ ULONG Fh,
    _In_ ULONG Hw,
    _In_ ULONG Raw,
    _In_ ULONG Causes)
{
    if (MessageId >= IWL_MSIX_VECTORS_MAX || Adapter->MsixFirstTaken[MessageId])
        return;
    Adapter->MsixFirstFh[MessageId] = Fh;
    Adapter->MsixFirstHw[MessageId] = Hw;
    Adapter->MsixFirstInt[MessageId] = Raw;
    Adapter->MsixFirstCauses[MessageId] = Causes;
    InterlockedExchange(&Adapter->MsixFirstTaken[MessageId], 1);
}

static
BOOLEAN
IwlIsr(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG MessageId,
    _Out_ PBOOLEAN QueueDefaultInterruptDpc,
    _Out_ PULONG TargetProcessors)
{
    ULONG Causes, Raw, Ict, Fh, MsixFh, MsixHw;

    InterlockedIncrement(&Adapter->IsrEntries);
    *QueueDefaultInterruptDpc = FALSE;
    *TargetProcessors = 0;
    if (!Adapter->Registers || !Adapter->IntMask)
        return FALSE;

    Raw = IwlRead32(Adapter, CSR_INT);
    Fh = 0;
    if (Adapter->MsixEnabled)
    {
        /* the two cause registers of the MSI-X block (pcie/rx.c:2294-2300), acknowledged as read
         * before anything else, as that handler does: the flow handler's causes but the receive
         * queues' own bits and queue 0 (IwlMsixFhAckMask), the hardware's whole; then translated
         * into CSR_INT's layout (IwlMsixCauses).  CSR_INT is read beside them for the two legacy
         * causes, WAKEUP and SW_ERR: in the MSI-X block WAKEUP is the hardware register's bit 1
         * (MSIX_HW_INT_CAUSES_REG_WAKEUP, pcie/rx.c:2443) and SW_ERR its bit 5 for this family
         * (2382-2386), so CSR_INT's bit 25 is read here as the legacy number only; the word is
         * acknowledged as read (write 1 to clear, iwl-csr.h:194-195) so nothing stale stays in it.
         * A word of all ones is a device that answers nothing, as in the MSI mode */
        MsixHw = IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD);
        MsixFh = IwlRead32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD);
        if (MsixHw != 0xFFFFFFFF)
            IwlWrite32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD, MsixHw);
        if (MsixFh != 0xFFFFFFFF)
            IwlWrite32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD, MsixFh & IwlMsixFhAckMask());
        Causes = IwlMsixCauses(MsixFh == 0xFFFFFFFF ? 0 : MsixFh, MsixHw == 0xFFFFFFFF ? 0 : MsixHw);
        if (Raw != 0xFFFFFFFF)
        {
            if (Raw)
                IwlWrite32(Adapter, CSR_INT, Raw);
            Raw &= CSR_INT_BIT_WAKEUP | CSR_INT_BIT_SW_ERR;
            Causes |= Raw;
        }
        else
        {
            Raw = 0;
        }
        IwlMsixNoteFirst(Adapter, MessageId, MsixFh, MsixHw, Raw, Causes);
        Ict = 0;
    }
    else
    {
        Causes = (Raw == 0xFFFFFFFF) ? 0 : Raw;
        /* the causes of the table beside CSR_INT's (iwlict.h), read here without the lock and without
         * draining it (IwlIctPeek): the worker drains the table and prints what the table alone
         * carried; nothing is printed or locked at device level */
        Ict = IwlIctPeek(Adapter);
        if (Ict && !Causes)
        {
            Adapter->IctIsrOnlyCause = Ict;
            Adapter->IctIsrRaw = Raw;
            InterlockedIncrement(&Adapter->IctIsrOnlyCount);
        }
        Causes |= Ict;
    }
    if (!Causes)
        return FALSE;
    /* the cause set the service routine took, kept for the worker's load line (isr-seen): one
     * interlocked OR, nothing else at device level */
    InterlockedOr(&Adapter->IsrSeenCauses, (LONG)Causes);

    /* the first restock at once, at device level (IwlRestockRxFromIsr): the firmware configured
     * the receive engine before it raised this cause */
    if (Causes & CSR_INT_BIT_ALIVE)
        IwlRestockRxFromIsr(Adapter);

    if (Adapter->MsixEnabled)
    {
        IwlMsixMask(Adapter);
    }
    else
    {
        Fh = IwlRead32(Adapter, CSR_FH_INT_STATUS);
        IwlWrite32(Adapter, CSR_INT_MASK, 0);
        IwlWrite32(Adapter, CSR_INT, Causes);
        IwlWrite32(Adapter, CSR_FH_INT_STATUS, Fh);
    }
    InterlockedOr(&Adapter->PendingCauses, (LONG)Causes);
    *QueueDefaultInterruptDpc = TRUE;
    return TRUE;
}

static
BOOLEAN
NTAPI
IwlInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _Out_ PBOOLEAN QueueDefaultInterruptDpc,
    _Out_ PULONG TargetProcessors)
{
    return IwlIsr(MiniportInterruptContext, 0, QueueDefaultInterruptDpc, TargetProcessors);
}

/* The message form (MSI or MSI-X): the id is the vector the bus routed, 0 for the one message */
static
BOOLEAN
NTAPI
IwlMessageInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _In_ ULONG MessageId,
    _Out_ PBOOLEAN QueueDefaultInterruptDpc,
    _Out_ PULONG TargetProcessors)
{
    return IwlIsr(MiniportInterruptContext, MessageId, QueueDefaultInterruptDpc, TargetProcessors);
}

static
VOID
IwlDpc(
    _In_ PIWL_ADAPTER Adapter)
{
    InterlockedIncrement(&Adapter->DpcEntries);
    KeSetEvent(&Adapter->WorkerEvent, IO_NETWORK_INCREMENT, FALSE);
}

static
VOID
NTAPI
IwlInterruptDpc(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _In_ PVOID MiniportDpcContext,
    _In_ PVOID ReceiveThrottleParameters,
    _In_ PVOID NdisReserved2)
{
    UNREFERENCED_PARAMETER(MiniportDpcContext);
    UNREFERENCED_PARAMETER(ReceiveThrottleParameters);
    UNREFERENCED_PARAMETER(NdisReserved2);

    IwlDpc(MiniportInterruptContext);
}

static
VOID
NTAPI
IwlMessageInterruptDpc(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _In_ ULONG MessageId,
    _In_ PVOID MiniportDpcContext,
    _In_ PVOID ReceiveThrottleParameters,
    _In_ PVOID NdisReserved2)
{
    UNREFERENCED_PARAMETER(MessageId);
    UNREFERENCED_PARAMETER(MiniportDpcContext);
    UNREFERENCED_PARAMETER(ReceiveThrottleParameters);
    UNREFERENCED_PARAMETER(NdisReserved2);

    IwlDpc(MiniportInterruptContext);
}

static
VOID
IwlMaskInterrupt(
    _In_ PIWL_ADAPTER Adapter)
{
    if (!Adapter->Registers)
        return;
    if (Adapter->MsixEnabled)
        IwlMsixMask(Adapter);
    else
        IwlWrite32(Adapter, CSR_INT_MASK, 0);
}

/* the phase's mask again in the mode's registers (IwlEnableInterrupts) */
static
VOID
IwlUnmaskInterrupt(
    _In_ PIWL_ADAPTER Adapter)
{
    if (Adapter->Registers)
        IwlEnableInterrupts(Adapter, Adapter->IntMask);
}

static
VOID
NTAPI
IwlDisableInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext)
{
    IwlMaskInterrupt(MiniportInterruptContext);
}

static
VOID
NTAPI
IwlEnableInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext)
{
    IwlUnmaskInterrupt(MiniportInterruptContext);
}

static
VOID
NTAPI
IwlDisableMessageInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _In_ ULONG MessageId)
{
    UNREFERENCED_PARAMETER(MessageId);

    IwlMaskInterrupt(MiniportInterruptContext);
}

static
VOID
NTAPI
IwlEnableMessageInterrupt(
    _In_ NDIS_HANDLE MiniportInterruptContext,
    _In_ ULONG MessageId)
{
    UNREFERENCED_PARAMETER(MessageId);

    IwlUnmaskInterrupt(MiniportInterruptContext);
}

/* The interrupt mode the bus left in the function's configuration space: the capability list
 * (PCI Local Bus Specification 3.0 section 6.7) and each capability's control word */
static
VOID
IwlPciInterruptCaps(
    _In_ PIWL_ADAPTER Adapter,
    _Out_ PUCHAR MsiCap,
    _Out_ PUSHORT MsiControl,
    _Out_ PUCHAR MsixCap,
    _Out_ PUSHORT MsixControl)
{
    UCHAR Pointer = 0, Entry[2], Depth = 0;

    *MsiCap = 0;
    *MsiControl = 0;
    *MsixCap = 0;
    *MsixControl = 0;
    if (NdisMGetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG,
                        FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.CapabilitiesPtr), &Pointer, 1) == 1)
    {
        while (Pointer && Pointer != 0xFF && Depth++ < 48 &&
               NdisMGetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG, Pointer, Entry, 2) == 2)
        {
            if (Entry[0] == PCI_CAPABILITY_ID_MSI)
            {
                *MsiCap = Pointer;
                if (NdisMGetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG, Pointer + 2,
                                    MsiControl, 2) != 2)
                    *MsiCap = 0;
            }
            else if (Entry[0] == PCI_CAPABILITY_ID_MSIX)
            {
                *MsixCap = Pointer;
                if (NdisMGetBusData(Adapter->MiniportAdapterHandle, PCI_WHICHSPACE_CONFIG, Pointer + 2,
                                    MsixControl, 2) != 2)
                    *MsixCap = 0;
            }
            Pointer = Entry[1];
        }
    }
}

/* Whether the bus left the function's MSI-X capability enabled: it enables the one it routed and
 * clears the other (drivers/bus/pci/pdo.c PdoStartDevice), so the INF's AllowMSIX, which that
 * policy reads, shows here whatever the bus made of it; a capability left disabled is not the
 * interrupt in use */
static
BOOLEAN
IwlPciMsixEnabled(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR MsiCap, MsixCap;
    USHORT MsiControl, MsixControl;

    IwlPciInterruptCaps(Adapter, &MsiCap, &MsiControl, &MsixCap, &MsixControl);
    return MsixCap != 0 && (MsixControl & PCI_MSIX_FLAGS_ENABLE) != 0;
}

/* Ask for the message interrupt the INF enables (MSISupported); NDIS answers with the connection
 * it made in InterruptType, which carries the message count but does not tell MSI from MSI-X, so
 * the mode is read back from the configuration space (IwlPciMsixEnabled): the device is programmed
 * for MSI-X only when the bus enabled it and the message reached NDIS, else for the single-message
 * MSI mode as before */
NDIS_STATUS
IwlRegisterInterrupt(
    _In_ PIWL_ADAPTER Adapter)
{
    NDIS_MINIPORT_INTERRUPT_CHARACTERISTICS Characteristics;
    NDIS_STATUS Status;

    if (!Adapter->HasInterrupt)
    {
        DPRINT1("IWLBE: no interrupt resource, polling only\n");
        return NDIS_STATUS_SUCCESS;
    }

    NdisZeroMemory(&Characteristics, sizeof(Characteristics));
    Characteristics.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_INTERRUPT;
    Characteristics.Header.Revision = NDIS_MINIPORT_INTERRUPT_REVISION_1;
    Characteristics.Header.Size = NDIS_SIZEOF_MINIPORT_INTERRUPT_CHARACTERISTICS_REVISION_1;
    Characteristics.InterruptHandler = IwlInterrupt;
    Characteristics.InterruptDpcHandler = IwlInterruptDpc;
    Characteristics.DisableInterruptHandler = IwlDisableInterrupt;
    Characteristics.EnableInterruptHandler = IwlEnableInterrupt;
    Characteristics.MsiSupported = TRUE;
    Characteristics.MsiSyncWithAllMessages = TRUE;
    Characteristics.MessageInterruptHandler = IwlMessageInterrupt;
    Characteristics.MessageInterruptDpcHandler = IwlMessageInterruptDpc;
    Characteristics.DisableMessageInterruptHandler = IwlDisableMessageInterrupt;
    Characteristics.EnableMessageInterruptHandler = IwlEnableMessageInterrupt;

    Status = NdisMRegisterInterruptEx(Adapter->MiniportAdapterHandle, Adapter, &Characteristics,
                                      &Adapter->InterruptHandle);
    if (Status != NDIS_STATUS_SUCCESS)
    {
        DPRINT1("IWLBE: MSI registration failed 0x%08lx, trying the line interrupt\n", Status);
        Characteristics.MsiSupported = FALSE;
        Characteristics.MsiSyncWithAllMessages = FALSE;
        Characteristics.MessageInterruptHandler = NULL;
        Characteristics.MessageInterruptDpcHandler = NULL;
        Characteristics.DisableMessageInterruptHandler = NULL;
        Characteristics.EnableMessageInterruptHandler = NULL;
        Status = NdisMRegisterInterruptEx(Adapter->MiniportAdapterHandle, Adapter, &Characteristics,
                                          &Adapter->InterruptHandle);
    }

    if (Status != NDIS_STATUS_SUCCESS)
    {
        DPRINT1("IWLBE: interrupt registration failed 0x%08lx, polling only\n", Status);
        Adapter->InterruptHandle = NULL;
    }
    else
    {
        Adapter->MsiMessages = (Characteristics.InterruptType == NDIS_CONNECT_MESSAGE_BASED &&
                                Characteristics.MessageInfoTable) ? Characteristics.MessageInfoTable->MessageCount : 0;
        Adapter->MsixEnabled = (Adapter->MsiMessages != 0 && IwlPciMsixEnabled(Adapter));
        DPRINT1("IWLBE: interrupt mode: %s, %lu message(s)\n",
                Adapter->MsixEnabled ? "msi-x" : (Adapter->MsiMessages ? "msi" : "line"), Adapter->MsiMessages);
    }
    return NDIS_STATUS_SUCCESS;
}

VOID
IwlDeregisterInterrupt(
    _In_ PIWL_ADAPTER Adapter)
{
    if (Adapter->InterruptHandle)
    {
        /* the device is stopped and masked by then (IwlStopDevice); the mask of the mode again */
        IwlMaskInterrupt(Adapter);
        NdisMDeregisterInterruptEx(Adapter->InterruptHandle);
        Adapter->InterruptHandle = NULL;
    }
}

static
VOID
IwlLogFwErrorTables(
    _In_ PIWL_ADAPTER Adapter);

static
VOID
IwlReportError(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Causes)
{
    ULONG Umac[IWL_ERR_TABLE_WORDS], Lmac1[IWL_ERR_TABLE_WORDS], Lmac2[IWL_ERR_TABLE_WORDS];
    IWL_FW_ASSERT Assert;

    if (Adapter->FirmwareDead)
        return;

    DPRINT1("IWLBE: firmware error, causes 0x%08lx GP_CNTRL 0x%08lx\n",
            Causes, IwlRead32(Adapter, CSR_GP_CNTRL));
    /* the receive engine's configuration as the error left it (IwlLogRfhRegs), before the tables */
    IwlLogRfhRegs(Adapter, "error");
    /* the ALIVE of this pass may be delivered and not yet read by the waiter: its addresses first */
    IwlNoteAliveErrorTables(Adapter);
    if (!IwlReadFwErrorTables(Adapter, Umac, Lmac1, Lmac2))
        DPRINT1("IWLBE: fw err table: NIC access not granted\n");
    IwlAppendFwErrorTable("fw err table", "umac", Adapter->ErrorTableUmac, Umac);
    IwlAppendFwErrorTable("fw err table", "lmac1", Adapter->ErrorTableLmac[0], Lmac1);
    IwlAppendFwErrorTable("fw err table", "lmac2", Adapter->ErrorTableLmac[1], Lmac2);
    IwlLogFwErrorTables(Adapter);
    IwlLogBootState(Adapter, "error");
    if (IwlFwAssertDecode(Umac, IWL_ERR_TABLE_WORDS, Lmac1, IWL_ERR_TABLE_WORDS, &Assert))
        IwlFirmwareAsserted(Adapter, &Assert, "error interrupt");
    else
        IwlMarkFirmwareDead(Adapter);
}

/* The error-table addresses of the ALIVE notification last delivered (iwlhw.h
 * IWL_ALIVE_*_ERR_TABLE: the two LMAC blocks and the UMAC block of the notification, each address
 * masked as the reference masks it, mvm/fw.c:205-214).  Called by the waiter once its ALIVE is
 * in and by the error path, where the same pass may have delivered the ALIVE the waiter has not
 * read yet. */
VOID
IwlNoteAliveErrorTables(
    _In_ PIWL_ADAPTER Adapter)
{
    if (!Adapter->NotifLength || Adapter->NotifGroup != IWL_GRP_LEGACY || Adapter->NotifCommand != IWL_CMD_ALIVE ||
        !InterlockedCompareExchange(&Adapter->Wait.Delivered, 0, 0) || Adapter->NotifLength < IWL_ALIVE_UMAC_ERR_TABLE + 4)
        return;
    Adapter->ErrorTableLmac[0] = IwlLe32(Adapter->NotifData + IWL_ALIVE_LMAC1_ERR_TABLE) & ~IWL_FW_ADDR_CACHE_CONTROL;
    Adapter->ErrorTableLmac[1] = IwlLe32(Adapter->NotifData + IWL_ALIVE_LMAC2_ERR_TABLE) & ~IWL_FW_ADDR_CACHE_CONTROL;
    Adapter->ErrorTableUmac = IwlLe32(Adapter->NotifData + IWL_ALIVE_UMAC_ERR_TABLE) & ~IWL_FW_ADDR_CACHE_CONTROL;
    DPRINT1("IWLBE: fw err tables: umac 0x%08lx lmac1 0x%08lx lmac2 0x%08lx (alive); tcm1 0x%08lx tcm2 0x%08lx "
            "rcm1 0x%08lx rcm2 0x%08lx (file)\n",
            Adapter->ErrorTableUmac, Adapter->ErrorTableLmac[0], Adapter->ErrorTableLmac[1],
            Adapter->Fw.TcmErrorTable[0], Adapter->Fw.TcmErrorTable[1], Adapter->Fw.RcmErrorTable[0],
            Adapter->Fw.RcmErrorTable[1]);
}

/* The TCM 1 and 2 and RCM 1 and 2 tables the image declares, raw (iwlhw.h IWL_TLV_TYPE_REGIONS,
 * IWL_ERR_TABLE_TCM_WORDS words each, the layouts cited there), and the IML/ROM dump of the
 * reference (fw/dump.c:296-322, family 22000 and later: UMAG_SB_CPU_2_STATUS the error/state,
 * UMAG_SB_CPU_1_STATUS data1, SB_MODIFY_CFG_FLAG as WFPM_AUTH_KEY_0, each through the UMAC
 * offset); the UMAC and LMAC tables are read and logged by the callers (IwlReadFwErrorTables,
 * IwlAppendFwErrorTable).  Read as the reference reads device memory (pcie/trans.c
 * iwl_trans_pcie_read_mem: HBUS_TARG_MEM_RADDR, then HBUS_TARG_MEM_RDAT) under one NIC-access
 * hold through the bus (iwlbe.bus_glue). */
static
VOID
IwlLogFwErrorTables(
    _In_ PIWL_ADAPTER Adapter)
{
    static const PCSTR Names[4] = { "tcm1", "tcm2", "rcm1", "rcm2" };
    ULONG Addresses[4], i, w, Length, Value;
    ULONG Error = 0xA5A5A5A5, Data1 = 0xA5A5A5A5, Auth0 = 0xA5A5A5A5;
    CHAR Text[384];
    IWL_BUS Bus;

    Addresses[0] = Adapter->Fw.TcmErrorTable[0];
    Addresses[1] = Adapter->Fw.TcmErrorTable[1];
    Addresses[2] = Adapter->Fw.RcmErrorTable[0];
    Addresses[3] = Adapter->Fw.RcmErrorTable[1];;
    IwlAdapterBus(&Bus, Adapter);
    for (i = 0; i < RTL_NUMBER_OF(Addresses); i++)
    {
        Length = 0;
        IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: fw err table ");
        IwlAppendText(Text, sizeof(Text), &Length, Names[i]);
        if (!Addresses[i])
        {
            IwlAppendText(Text, sizeof(Text), &Length, ": none reported\n");
            DPRINT1("%s", Text);
            continue;
        }
        IwlAppendText(Text, sizeof(Text), &Length, " @0x");
        IwlAppendHex(Text, sizeof(Text), &Length, Addresses[i], 8);
        IwlAppendText(Text, sizeof(Text), &Length, ":");
        if (Bus.GrabNicAccess(Bus.Context))
        {
            for (w = 0; w < IWL_ERR_TABLE_TCM_WORDS; w++)
            {
                IwlWrite32(Adapter, HBUS_TARG_MEM_RADDR, Addresses[i] + 4 * w);
                Value = IwlRead32(Adapter, HBUS_TARG_MEM_RDAT);
                IwlAppendText(Text, sizeof(Text), &Length, " ");
                IwlAppendHex(Text, sizeof(Text), &Length, Value, 8);
            }
            Bus.ReleaseNicAccess(Bus.Context);
        }
        else
        {
            IwlAppendText(Text, sizeof(Text), &Length, " NIC access not granted");
        }
        DPRINT1("%s\n", Text);
    }

    if (Bus.GrabNicAccess(Bus.Context))
    {
        Error = IwlBusReadPrph(&Bus, UMAG_SB_CPU_2_STATUS + IWL_UMAC_PRPH_OFFSET);
        Data1 = IwlBusReadPrph(&Bus, UMAG_SB_CPU_1_STATUS + IWL_UMAC_PRPH_OFFSET);
        Auth0 = IwlBusReadPrph(&Bus, SB_MODIFY_CFG_FLAG + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: iml/rom: error/state 0x%08lx sysassert 0x%04lx data1 0x%08lx wfpm-auth-key0 0x%08lx\n",
            Error, Error >> 16, Data1, Auth0);
}

/* The secure boot CPU status is a UMAC peripheral: the reference driver reads it through
 * its UMAC accessor, which adds the 0x300000 offset; without it the read lands elsewhere. */
VOID
IwlLogBootState(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PCSTR Reason)
{
    ULONG Stage = 0, Ipc = 0, Sleep = 0;
    IWL_BUS Bus;
    ULONG Sb1 = 0xA5A5A5A5, Sb2 = 0xA5A5A5A5;

    if (Adapter->PrphInfo.Va)
    {
        Stage = IwlLe32((PUCHAR)Adapter->PrphInfo.Va + IWL_PI_BOOT_STAGE);
        Ipc = IwlLe32((PUCHAR)Adapter->PrphInfo.Va + IWL_PI_IPC_STATUS);
        Sleep = IwlLe32((PUCHAR)Adapter->PrphInfo.Va + IWL_PI_SLEEP_NOTIF);
    }
    /* the peripheral reads under one NIC-access hold, through the bus (iwlbe.bus_glue) */
    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        Sb1 = IwlBusReadPrph(&Bus, UMAG_SB_CPU_1_STATUS + IWL_UMAC_PRPH_OFFSET);
        Sb2 = IwlBusReadPrph(&Bus, UMAG_SB_CPU_2_STATUS + IWL_UMAC_PRPH_OFFSET);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: boot state (%s): secboot1 0x%08lx secboot2 0x%08lx stage 0x%08lx "
            "ipc 0x%08lx sleep 0x%08lx iml_resp 0x%08lx\n",
            Reason, Sb1, Sb2, Stage, Ipc, Sleep, IwlRead32(Adapter, CSR_IML_RESP_ADDR));
}

/* One line of the control registers and the peripheral-information page while the firmware boots:
 * nothing but control-register reads and the page in memory, no peripheral access */
VOID
IwlLogBootSample(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Milliseconds)
{
    ULONG Stage = 0, Ipc = 0, Sleep = 0;

    if (Adapter->PrphInfo.Va)
    {
        Stage = IwlLe32((PUCHAR)Adapter->PrphInfo.Va + IWL_PI_BOOT_STAGE);
        Ipc = IwlLe32((PUCHAR)Adapter->PrphInfo.Va + IWL_PI_IPC_STATUS);
        Sleep = IwlLe32((PUCHAR)Adapter->PrphInfo.Va + IWL_PI_SLEEP_NOTIF);
    }
    DPRINT1("IWLBE: boot %lu ms: int 0x%08lx seen 0x%08lx hw 0x%08lx gp1 0x%08lx iml %lu cr_tail %lu "
            "stage 0x%08lx ipc 0x%08lx sleep 0x%08lx isr %lu dpc %lu\n",
            Milliseconds, IwlRead32(Adapter, CSR_INT), Adapter->LoadCausesSeen,
            IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD), IwlRead32(Adapter, CSR_UCODE_DRV_GP1),
            IwlRead32(Adapter, CSR_IML_RESP_ADDR), IwlLe16(Adapter->RxStatus.Va), Stage, Ipc, Sleep,
            (ULONG)Adapter->IsrEntries, (ULONG)Adapter->DpcEntries);
}

/* At the end of an unsuccessful wait: the program counters of the image's own table (TLV 68), each
 * read at its absolute address; the receive rings and the first receive buffer as the device left
 * them; and the interrupt capability the bus gave the function (the capability list of the
 * configuration space, PCI Local Bus Specification 3.0 section 6.7) */
VOID
IwlLogBootEnd(
    _In_ PIWL_ADAPTER Adapter)
{
    UCHAR MsiCap = 0, MsixCap = 0;
    USHORT MsiControl = 0, MsixControl = 0;
    const UCHAR *Used = Adapter->RxUsedBd.Va, *Name;
    CHAR Text[512];
    ULONG i, j, Length, Value;
    ULONG Arc1 = 0xA5A5A5A5, Lmac2 = 0xA5A5A5A5, Lmac1 = 0xA5A5A5A5, SbCfg = 0xA5A5A5A5, ScuDw9 = 0xA5A5A5A5;
    IWL_BUS Bus;

    Length = 0;
    IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: boot end pc:");
    IwlAdapterBus(&Bus, Adapter);
    if (Bus.GrabNicAccess(Bus.Context))
    {
        for (i = 0; i < Adapter->Fw.PcCount; i++)
        {
            Value = IwlBusReadPrph(&Bus, Adapter->Fw.Pc[i].Address);
            IwlAppendChar(Text, sizeof(Text), &Length, ' ');
            for (Name = Adapter->Fw.Pc[i].Name, j = 0; j < 15 && Name[j] >= ' '; j++)
                IwlAppendChar(Text, sizeof(Text), &Length, (CHAR)Name[j]);
            IwlAppendText(Text, sizeof(Text), &Length, "=0x");
            IwlAppendHex(Text, sizeof(Text), &Length, Value, 8);
        }
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("%s\n", Text);

    IwlLogPrphEcho(Adapter);

    /* the power-down notifications the reference prints after the alive wait for AX210 and later
     * (mvm/fw.c:331-342): four through the UMAC offset, CNVI_SCU_SEQ_DATA_DW9 without it, raw
     * values, each under the name the reference prints it as: WFPM_ARC1_PD_NOTIFICATION as
     * WFPM_UMAC_PD_NOTIFICATION, WFPM_LMAC2_PD_NOTIFICATION, WFPM_LMAC1_PD_NOTIFICATION (the
     * error path's, mvm/fw.c:265-266), SB_MODIFY_CFG_FLAG as WFPM_AUTH_KEY_0, CNVI_SCU_SEQ_DATA_DW9 */
    if (Bus.GrabNicAccess(Bus.Context))
    {
        Arc1 = IwlBusReadPrph(&Bus, WFPM_ARC1_PD_NOTIFICATION + IWL_UMAC_PRPH_OFFSET);
        Lmac2 = IwlBusReadPrph(&Bus, WFPM_LMAC2_PD_NOTIFICATION + IWL_UMAC_PRPH_OFFSET);
        Lmac1 = IwlBusReadPrph(&Bus, WFPM_LMAC1_PD_NOTIFICATION + IWL_UMAC_PRPH_OFFSET);
        SbCfg = IwlBusReadPrph(&Bus, SB_MODIFY_CFG_FLAG + IWL_UMAC_PRPH_OFFSET);
        ScuDw9 = IwlBusReadPrph(&Bus, CNVI_SCU_SEQ_DATA_DW9);
        Bus.ReleaseNicAccess(Bus.Context);
    }
    DPRINT1("IWLBE: wfpm: umac 0x%08lx lmac2 0x%08lx lmac1 0x%08lx auth-key0 0x%08lx cnvi-dw9 0x%08lx\n",
            Arc1, Lmac2, Lmac1, SbCfg, ScuDw9);

    Length = 0;
    IwlAppendText(Text, sizeof(Text), &Length, "IWLBE: boot end rx: stts 0x");
    IwlAppendHex(Text, sizeof(Text), &Length, IwlLe16(Adapter->RxStatus.Va), 4);
    IwlAppendText(Text, sizeof(Text), &Length, " used");
    for (i = 0; i < 4; i++)
    {
        IwlAppendText(Text, sizeof(Text), &Length, " ");
        IwlAppendHex(Text, sizeof(Text), &Length, IwlLe32(Used + 4 * i), 8);
    }
    if (Adapter->RbVa[0])
    {
        IwlAppendText(Text, sizeof(Text), &Length, " rb0");
        for (i = 0; i < 16; i++)
        {
            IwlAppendText(Text, sizeof(Text), &Length, " ");
            IwlAppendHex(Text, sizeof(Text), &Length, Adapter->RbVa[0][i], 2);
        }
    }
    DPRINT1("%s\n", Text);

    IwlPciInterruptCaps(Adapter, &MsiCap, &MsiControl, &MsixCap, &MsixControl);
    DPRINT1("IWLBE: pci int: msi cap 0x%02x ctl 0x%04x msix cap 0x%02x ctl 0x%04x (msi ena %u, msix ena %u, mask %u)\n",
            MsiCap, MsiControl, MsixCap, MsixControl,
            (MsiControl & PCI_MSI_FLAGS_ENABLE) != 0, (MsixControl & PCI_MSIX_FLAGS_ENABLE) != 0,
            (MsixControl & PCI_MSIX_FLAGS_MASKALL) != 0);
}

/* The first interrupt on each MSI-X vector as the service routine recorded it (IwlMsixNoteFirst),
 * one line per vector, once: the cause registers as read, CSR_INT as read beside them and the
 * causes the service routine took from them */
static
VOID
IwlLogMsixFirst(
    _In_ PIWL_ADAPTER Adapter)
{
    ULONG i;

    for (i = 0; i < IWL_MSIX_VECTORS_MAX; i++)
    {
        if (InterlockedCompareExchange(&Adapter->MsixFirstTaken[i], 1, 1) != 1 ||
            InterlockedCompareExchange(&Adapter->MsixFirstTaken[i], 2, 1) != 1)
            continue;
        DPRINT1("IWLBE: msix first int vector %lu: fh 0x%08lx hw 0x%08lx int 0x%08lx causes 0x%08lx\n",
                i, Adapter->MsixFirstFh[i], Adapter->MsixFirstHw[i], Adapter->MsixFirstInt[i],
                Adapter->MsixFirstCauses[i]);
    }
}

static const PCSTR IwlWorkerPhaseNames[IWL_WORKER_PHASE_COUNT] =
{
    "waiting", "pass begin", "service", "dispatch", "indicate", "restock", "re-arm", "pump", "send", "complete"
};

PCSTR
IwlWorkerPhaseName(
    _In_ ULONG Phase)
{
    return Phase < IWL_WORKER_PHASE_COUNT ? IwlWorkerPhaseNames[Phase] : "?";
}

static
VOID
NTAPI
IwlWorkerThread(
    _In_ PVOID Context)
{
    PIWL_ADAPTER Adapter = Context;
    LARGE_INTEGER Timeout, Now;
    ULONG Causes, Polled, Fh, MsixFh, MsixHw;

    Timeout.QuadPart = -(LONGLONG)IWL_WORKER_POLL_MS * 10000;
    while (!Adapter->WorkerStop)
    {
        IwlWorkerPhase(Adapter, IWL_WORKER_WAITING);
        KeWaitForSingleObject(&Adapter->WorkerEvent, Executive, KernelMode, FALSE, &Timeout);
        if (Adapter->WorkerStop)
            break;

        /* the pass from here to the end of the pump: its length and its longest phase go to the
         * log when it ran past IWL_SLOW_PASS_MS (the receive side is not served while it runs) */
        Now.QuadPart = KeQueryInterruptTime();
        Adapter->WorkerPassTick = Now.QuadPart;
        Adapter->WorkerLongestMs = 0;
        Adapter->WorkerLongestPhase = IWL_WORKER_WAITING;
        IwlWorkerPhase(Adapter, IWL_WORKER_PASS_BEGIN);

        Causes = (ULONG)InterlockedExchange(&Adapter->PendingCauses, 0);
        if (Adapter->Registers && Adapter->DeviceEnabled && !Adapter->Restarting)
        {
            /* a pass through the device: the restart (mlme.c IwlRestartFirmware) waits for its end
             * before it stops the device and holds the worker off until the firmware is kicked again */
            InterlockedIncrement(&Adapter->WorkerInPass);
            /* the table's causes beside CSR_INT's (iwlict.h) */
            Causes |= IwlIctRead(Adapter);
            /* the service routine's record of an interrupt only the table carried, bounded */
            if (Adapter->IctIsrOnlyCount != (LONG)Adapter->IctIsrPrinted &&
                InterlockedIncrement(&Adapter->IctTraceLines) <= IWL_ICT_TRACE_MAX)
            {
                Adapter->IctIsrPrinted = (ULONG)Adapter->IctIsrOnlyCount;
                DPRINT1("IWLBE: ict cause 0x%08lx (CSR_INT 0x%08lx)\n",
                        Adapter->IctIsrOnlyCause, Adapter->IctIsrRaw);
            }
            Fh = 0;
            if (Adapter->MsixEnabled)
            {
                /* the two cause registers of the MSI-X block, acknowledged and translated as the
                 * service routine does (IwlIsr), with CSR_INT's two legacy causes beside them; a
                 * word of all ones is a device that answers nothing, the hardware error as before */
                MsixHw = IwlRead32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD);
                if (MsixHw == 0xFFFFFFFF)
                {
                    Causes |= CSR_INT_BIT_HW_ERR;
                }
                else
                {
                    MsixFh = IwlRead32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD);
                    IwlWrite32(Adapter, CSR_MSIX_HW_INT_CAUSES_AD, MsixHw);
                    if (MsixFh != 0xFFFFFFFF)
                        IwlWrite32(Adapter, CSR_MSIX_FH_INT_CAUSES_AD, MsixFh & IwlMsixFhAckMask());
                    Causes |= IwlMsixCauses(MsixFh == 0xFFFFFFFF ? 0 : MsixFh, MsixHw);
                    Polled = IwlRead32(Adapter, CSR_INT);
                    if (Polled != 0xFFFFFFFF && Polled)
                    {
                        IwlWrite32(Adapter, CSR_INT, Polled);
                        Causes |= Polled & (CSR_INT_BIT_WAKEUP | CSR_INT_BIT_SW_ERR);
                    }
                }
                /* the first interrupt on each vector, one line per vector, once */
                IwlLogMsixFirst(Adapter);
            }
            else
            {
                Polled = IwlRead32(Adapter, CSR_INT);
                if (Polled && Polled != 0xFFFFFFFF)
                {
                    Fh = IwlRead32(Adapter, CSR_FH_INT_STATUS);
                    IwlWrite32(Adapter, CSR_INT, Polled);
                    IwlWrite32(Adapter, CSR_FH_INT_STATUS, Fh);
                    Causes |= Polled;
                }
                else if (Polled == 0xFFFFFFFF)
                {
                    Causes |= CSR_INT_BIT_HW_ERR;
                }
            }

            /* the receive rings before anything else: a notification this pass dispatches must be
             * recorded as delivered before the error path of the same pass signals the waiter */
            IwlServiceRx(Adapter);

            /* While the firmware boots, one line per new interrupt cause set, bounded, with UREG_CHICK
             * read back (its mode bit is the interrupt mode the host wrote before the kick,
             * iwl-prph.h:455-457) and the cause sets the service routine took so far (isr-seen) beside
             * the worker's own (int) */
            if (Adapter->Loading)
                Adapter->LoadCausesSeen |= Causes;
            if (Adapter->Loading && Causes && Causes != Adapter->LastLoadCauses)
            {
                Adapter->LastLoadCauses = Causes;
                if (InterlockedIncrement(&Adapter->LoadTraceLines) <= IWL_LOAD_TRACE_MAX)
                {
                    IWL_BUS Bus;
                    ULONG Chick = 0xA5A5A5A5;

                    Now.QuadPart = KeQueryInterruptTime();
                    IwlAdapterBus(&Bus, Adapter);
                    if (Bus.GrabNicAccess(Bus.Context))
                    {
                        Chick = IwlBusReadPrph(&Bus, UREG_CHICK + IWL_UMAC_PRPH_OFFSET);
                        Bus.ReleaseNicAccess(Bus.Context);
                    }
                    DPRINT1("IWLBE: load: int 0x%08lx isr-seen 0x%08lx fh 0x%08lx cr_tail %lu gp1 0x%08lx chick 0x%08lx %lu ms\n",
                            Causes, (ULONG)Adapter->IsrSeenCauses, Fh, IwlLe16(Adapter->RxStatus.Va),
                            IwlRead32(Adapter, CSR_UCODE_DRV_GP1), Chick,
                            (ULONG)((Now.QuadPart - Adapter->KickTick.QuadPart) / 10000));
                }
            }

            if (Causes & CSR_INT_BIT_ALIVE)
            {
                /* the receive engine's configuration as the worker first sees the ALIVE cause, after the
                 * service routine's write of the pointer and before the worker's own (IwlLogRfhRegs) */
                IwlLogRfhRegs(Adapter, "alive");
                IwlRearmChickAtAlive(Adapter);
                /* the table again at the ALIVE cause, before the pointer (trans-gen2.c:381), the MSI
                 * mode only: in MSI-X mode the table is never enabled */
                if (!Adapter->MsixEnabled)
                    IwlIctReset(Adapter);
                IwlRestockRx(Adapter);
            }
            if (Causes & CSR_INT_BIT_RF_KILL)
                DPRINT1("IWLBE: radio switch %s\n",
                        (IwlRead32(Adapter, CSR_GP_CNTRL) & CSR_GP_CNTRL_RFKILL) ? "on" : "off");
            if (Causes & CSR_INT_BIT_CT_KILL)
                DPRINT1("IWLBE: critical temperature shutdown\n");

            if (Causes & (CSR_INT_BIT_HW_ERR | CSR_INT_BIT_SW_ERR))
                IwlReportError(Adapter, Causes);

            /* the phase's mask again, in the registers of the mode */
            if (Adapter->IntMask)
            {
                IwlWorkerPhase(Adapter, IWL_WORKER_REARM);
                IwlEnableInterrupts(Adapter, Adapter->IntMask);
            }
            InterlockedDecrement(&Adapter->WorkerInPass);
        }

        IwlTxPump(Adapter);

        Now.QuadPart = KeQueryInterruptTime();
        if (Now.QuadPart - Adapter->WorkerPassTick >= (ULONGLONG)IWL_SLOW_PASS_MS * 10000)
        {
            DPRINT1("IWLBE: pass took %lu ms, longest phase %s %lu ms, ended in %s\n",
                    (ULONG)((Now.QuadPart - Adapter->WorkerPassTick) / 10000),
                    IwlWorkerPhaseName(Adapter->WorkerLongestPhase), (ULONG)(Adapter->WorkerLongestMs / 10000),
                    IwlWorkerPhaseName((ULONG)Adapter->WorkerPhase));
        }
    }

    KeSetEvent(&Adapter->WorkerStopped, IO_NO_INCREMENT, FALSE);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

NTSTATUS
IwlStartWorker(
    _In_ PIWL_ADAPTER Adapter)
{
    HANDLE ThreadHandle;
    NTSTATUS Status;

    Status = PsCreateSystemThread(&ThreadHandle, THREAD_ALL_ACCESS, NULL, NULL, NULL, IwlWorkerThread, Adapter);
    if (!NT_SUCCESS(Status))
        return Status;

    ObReferenceObjectByHandle(ThreadHandle, THREAD_ALL_ACCESS, NULL, KernelMode, (PVOID *)&Adapter->WorkerThread, NULL);
    ZwClose(ThreadHandle);
    return STATUS_SUCCESS;
}

VOID
IwlStopWorker(
    _In_ PIWL_ADAPTER Adapter)
{
    if (!Adapter->WorkerThread)
        return;

    Adapter->WorkerStop = TRUE;
    KeSetEvent(&Adapter->WorkerEvent, IO_NETWORK_INCREMENT, FALSE);
    KeWaitForSingleObject(&Adapter->WorkerStopped, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(Adapter->WorkerThread);
    Adapter->WorkerThread = NULL;
}
