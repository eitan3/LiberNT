/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Boot-time register sequences and structure builders, free of NDIS so the
 *              host tests can run them on a fake bus. Only plain C types; the callers
 *              adapt the adapter's register access through IWL_BUS.
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/*
 * The register access a sequence needs. The peripheral (PRPH) callbacks run with NIC
 * access already held by the sequence: GrabNicAccess succeeded and ReleaseNicAccess has
 * not run yet. Write8 reaches the one-byte control and status registers. Every callback
 * takes the context the bus carries, so a sequence reaches the registers only through
 * the bus (the IwlBus* inlines below), never by calling a callback itself.
 */
typedef struct _IWL_BUS
{
    void *Context;
    void (*Write32)(void *Context, unsigned int Offset, unsigned int Value);
    unsigned int (*Read32)(void *Context, unsigned int Offset);
    void (*Write8)(void *Context, unsigned int Offset, unsigned char Value);
    void (*WritePrph)(void *Context, unsigned int Address, unsigned int Value);
    unsigned int (*ReadPrph)(void *Context, unsigned int Address);
    int (*GrabNicAccess)(void *Context);
    void (*ReleaseNicAccess)(void *Context);
} IWL_BUS, *PIWL_BUS;

static inline
void
IwlBootPutLe32(
    unsigned char *Data,
    unsigned int Value)
{
    Data[0] = (unsigned char)Value;
    Data[1] = (unsigned char)(Value >> 8);
    Data[2] = (unsigned char)(Value >> 16);
    Data[3] = (unsigned char)(Value >> 24);
}

static inline
void
IwlBootPutLe16(
    unsigned char *Data,
    unsigned int Value)
{
    Data[0] = (unsigned char)Value;
    Data[1] = (unsigned char)(Value >> 8);
}

static inline
void
IwlBootPutLe64(
    unsigned char *Data,
    unsigned long long Value)
{
    IwlBootPutLe32(Data, (unsigned int)Value);
    IwlBootPutLe32(Data + 4, (unsigned int)(Value >> 32));
}

static inline
unsigned int
IwlBootGetLe32(
    const unsigned char *Data)
{
    return (unsigned int)Data[0] | ((unsigned int)Data[1] << 8) |
           ((unsigned int)Data[2] << 16) | ((unsigned int)Data[3] << 24);
}

static inline
unsigned int
IwlBootGetLe16(
    const unsigned char *Data)
{
    return (unsigned int)Data[0] | ((unsigned int)Data[1] << 8);
}

static inline
void
IwlBootZero(
    unsigned char *Data,
    unsigned int Length)
{
    while (Length--)
        *Data++ = 0;
}

/* A 64-bit peripheral write is the low dword then the high dword (iwl-fh.h, iwl-prph.h). */
static inline
void
IwlBusWritePrph64(
    PIWL_BUS Bus,
    unsigned int Address,
    unsigned long long Value)
{
    Bus->WritePrph(Bus->Context, Address, (unsigned int)Value);
    Bus->WritePrph(Bus->Context, Address + 4, (unsigned int)(Value >> 32));
}

/*
 * The peripheral scratch the boot ROM reads (struct iwl_prph_scratch of Linux iwlwifi
 * fw/api/ctxt-info-v2.h, GPL-2.0 OR BSD-3-Clause; the byte offsets are IWL_PS_* of
 * iwlhw.h): the version block (the hardware revision as the MAC id, the size in dwords),
 * the control flags (4 K receive buffers, the multi-queue mode and its 256-byte format),
 * the free ring address, and the DRAM addresses of the LMAC, UMAC and paging sections.
 * The caller has copied the sections and passes their addresses in image order.
 */
static inline
void
IwlBootPrphScratch(
    unsigned char *Scratch,
    unsigned int HwRevision,
    unsigned long long FreeRing,
    const unsigned long long *Lmac,
    unsigned int LmacCount,
    const unsigned long long *Umac,
    unsigned int UmacCount,
    const unsigned long long *Paging,
    unsigned int PagingCount)
{
    unsigned int i;

    IwlBootZero(Scratch, IWL_PS_SIZE);
    IwlBootPutLe16(Scratch + IWL_PS_VERSION, HwRevision & 0xFFFF);
    IwlBootPutLe16(Scratch + IWL_PS_VERSION + 2, 0);
    IwlBootPutLe16(Scratch + IWL_PS_VERSION + 4, IWL_PS_SIZE / 4);
    IwlBootPutLe32(Scratch + IWL_PS_CONTROL,
                   IWL_PS_RB_SIZE_4K | IWL_PS_MTR_MODE | IWL_PS_MTR_FORMAT_256B);
    IwlBootPutLe64(Scratch + IWL_PS_RBD, FreeRing);
    for (i = 0; i < LmacCount && i < IWL_CI_DRAM_ENTRIES; i++)
        IwlBootPutLe64(Scratch + IWL_PS_DRAM_LMAC + 8 * i, Lmac[i]);
    for (i = 0; i < UmacCount && i < IWL_CI_DRAM_ENTRIES; i++)
        IwlBootPutLe64(Scratch + IWL_PS_DRAM_UMAC + 8 * i, Umac[i]);
    for (i = 0; i < PagingCount && i < IWL_CI_DRAM_ENTRIES; i++)
        IwlBootPutLe64(Scratch + IWL_PS_DRAM_VIRTUAL + 8 * i, Paging[i]);
}

/*
 * The context information the boot ROM reads (struct iwl_context_info_v2 of the same
 * header; the byte offsets are IWL_CI2_* of iwlhw.h): the peripheral info page and the
 * scratch, its size without the FSEQ part, the three RX index pointers (the host's head
 * and the two tails the hardware insists on having), and the command and receive rings.
 */
static inline
void
IwlBootContextInfo(
    unsigned char *Info,
    unsigned long long PrphInfo,
    unsigned long long PrphScratch,
    unsigned long long CrHead,
    unsigned long long TrTail,
    unsigned long long CrTail,
    unsigned long long MtrBase,
    unsigned long long McrBase,
    unsigned int MtrSize,
    unsigned int McrSize)
{
    IwlBootZero(Info, IWL_CI2_SIZE);
    IwlBootPutLe64(Info + IWL_CI2_PRPH_INFO, PrphInfo);
    IwlBootPutLe64(Info + IWL_CI2_CR_HEAD, CrHead);
    IwlBootPutLe64(Info + IWL_CI2_TR_TAIL, TrTail);
    IwlBootPutLe64(Info + IWL_CI2_CR_TAIL, CrTail);
    IwlBootPutLe64(Info + IWL_CI2_MTR_BASE, MtrBase);
    IwlBootPutLe64(Info + IWL_CI2_MCR_BASE, McrBase);
    IwlBootPutLe16(Info + IWL_CI2_MTR_SIZE, MtrSize);
    IwlBootPutLe16(Info + IWL_CI2_MCR_SIZE, McrSize);
    IwlBootPutLe64(Info + IWL_CI2_PRPH_SCRATCH, PrphScratch);
    IwlBootPutLe32(Info + IWL_CI2_PRPH_SCRATCH_SIZE, IWL_PS_SIZE_COMMON);
}

static inline
unsigned int
IwlBusReadPrph(
    PIWL_BUS Bus,
    unsigned int Address)
{
    return Bus->ReadPrph(Bus->Context, Address);
}

static inline
unsigned long long
IwlBusReadPrph64(
    PIWL_BUS Bus,
    unsigned int Address)
{
    return (unsigned long long)Bus->ReadPrph(Bus->Context, Address) |
           ((unsigned long long)Bus->ReadPrph(Bus->Context, Address + 4) << 32);
}

/*
 * Program the receive DMA engine for the single RX queue before the firmware is
 * started: stop the engine, point it at the free ring, the used ring and the status
 * word the host polls, reset its indices, then enable it with 4 K buffers, a 512-entry
 * ring and 128-byte chunks, and set the interrupt coalescing default. The technique is
 * that of iwlwifi's iwl_pcie_rx_mq_hw_init (pcie/rx.c, GPL-2.0 OR BSD-3-Clause);
 * the register numbers are iwl-fh.h's. Returns 0 when NIC access could not be taken.
 */
static inline
int
IwlRxHwProgram(
    PIWL_BUS Bus,
    unsigned long long FreeRing,
    unsigned long long UsedRing,
    unsigned long long StatusWord)
{
    if (!Bus->GrabNicAccess(Bus->Context))
        return 0;

    /* Stop Rx DMA and disable the queue operation */
    Bus->WritePrph(Bus->Context, RFH_RXF_DMA_CFG, 0);
    Bus->WritePrph(Bus->Context, RFH_RXF_RXQ_ACTIVE, 0);

    /* Where the free ring, the used ring and the status word live, then the indices */
    IwlBusWritePrph64(Bus, RFH_Q_FRBDCB_BA_LSB(0), FreeRing);
    IwlBusWritePrph64(Bus, RFH_Q_URBDCB_BA_LSB(0), UsedRing);
    IwlBusWritePrph64(Bus, RFH_Q_URBD_STTS_WPTR_LSB(0), StatusWord);
    Bus->WritePrph(Bus->Context, RFH_Q_FRBDCB_WIDX(0), 0);
    Bus->WritePrph(Bus->Context, RFH_Q_FRBDCB_RIDX(0), 0);
    Bus->WritePrph(Bus->Context, RFH_Q_URBDCB_WIDX(0), 0);

    /* Enable Rx DMA: 4 K buffers, at least 4 or 8 free, drop frames too large, 512 RBDs */
    Bus->WritePrph(Bus->Context, RFH_RXF_DMA_CFG,
                   RFH_DMA_EN_ENABLE_VAL | RFH_RXF_DMA_RB_SIZE_4K | RFH_RXF_DMA_MIN_RB_4_8 |
                   RFH_RXF_DMA_DROP_TOO_LARGE | RFH_RXF_DMA_RBDCB_SIZE_512);

    /* DMA snooping, queue 0 as the default, 128-byte chunks (PCIe, not integrated IOSF) */
    Bus->WritePrph(Bus->Context, RFH_GEN_CFG,
                   RFH_GEN_CFG_RFH_DMA_SNOOP | RFH_GEN_CFG_DEFAULT_RXQ_NUM_0 |
                   RFH_GEN_CFG_SERVICE_DMA_SNOOP | RFH_GEN_CFG_RB_CHUNK_SIZE_128);

    /* Queue 0 active (the low bit) and its "second" flag (bit 16), as the reference sets */
    Bus->WritePrph(Bus->Context, RFH_RXF_RXQ_ACTIVE, IWL_BIT(0) | IWL_BIT(16));

    Bus->ReleaseNicAccess(Bus->Context);

    /* Interrupt coalescing timer to its default: one byte at 0x004 */
    Bus->Write8(Bus->Context, CSR_INT_COALESCING, IWL_HOST_INT_TIMEOUT_DEF);
    return 1;
}
