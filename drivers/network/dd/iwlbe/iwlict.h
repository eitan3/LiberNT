/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The interrupt-cause table in DRAM: its size, its register value and the cause
 *              reader, free of NDIS so the host tests can run them on a plain table
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/* Re-declared from Linux iwlwifi pcie/rx.c:1744-1746 (GPL-2.0 OR BSD-3-Clause; definitions only):
 * the table is ICT_SIZE bytes of ICT_COUNT 32-bit entries, and the device takes its address as
 * bits 31:12 of a 32-bit register (ICT_SHIFT 12), so it lies below 4 GiB and on a 4 KiB boundary */
#define IWL_ICT_SHIFT                   12
#define IWL_ICT_SIZE                    (1UL << IWL_ICT_SHIFT)
#define IWL_ICT_COUNT                   (IWL_ICT_SIZE / 4)

/* The value of CSR_DRAM_INT_TBL_REG for a table at Pa (pcie/rx.c iwl_pcie_reset_ict:2226-2230):
 * the address above bit 12, with ENABLE, WRAP_CHECK and WRITE_POINTER (iwlhw.h, iwl-csr.h:465-467) */
static inline
unsigned int
IwlIctRegister(
    unsigned long long Pa)
{
    return (unsigned int)(Pa >> IWL_ICT_SHIFT) |
           CSR_DRAM_INT_TBL_ENABLE | CSR_DRAM_INT_TBL_WRAP_CHECK | CSR_DRAM_INT_TBL_WRITE_POINTER;
}

/* The causes the device left in the table, in the bit layout of CSR_INT (pcie/rx.c
 * iwl_pcie_int_cause_ict:1756-1806): nothing when the entry at the saved index is zero; else the
 * entries from there up to the first zero are OR-ed and cleared, and the index stops on that zero
 * entry, wrapped to the table.  The table's layout is not CSR_INT's: bits 0-7 are the same and
 * bits 8-15 are CSR_INT's bits 24-31 (the receive DMA bit is 15 in the table and 31 in CSR_INT); a
 * word of all ones is ignored, and bits 18 or 19 standing count as the receive bit (the
 * reference's hardware workaround, 1790-1802).  Table is the host's non-cached mapping of the
 * table, which the device writes by DMA */
static inline
unsigned int
IwlIctCause(
    volatile unsigned int *Table,
    unsigned int *Index)
{
    unsigned int Read = Table[*Index], Val = 0;

    if (!Read)
        return 0;
    do
    {
        Val |= Read;
        Table[*Index] = 0;
        *Index = (*Index + 1) & (IWL_ICT_COUNT - 1);
        Read = Table[*Index];
    } while (Read);
    if (Val == 0xFFFFFFFF)
        Val = 0;
    if (Val & 0xC0000)
        Val |= 0x8000;
    return (0xFF & Val) | ((0xFF00 & Val) << 16);
}
