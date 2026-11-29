/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The MSI-X interrupt mode's tables: the cause-to-vector table (IVAR), the enabled
 *              cause sets of each phase, and the translation of the two cause registers into the
 *              layout of CSR_INT, free of NDIS so the host tests can run them
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/* The MSI-X block of BAR0, re-declared from Linux iwlwifi iwl-csr.h:601-611 (GPL-2.0 OR
 * BSD-3-Clause; definitions only): CSR_MSIX_BASE 0x2000, the flow handler's and the hardware's
 * cause registers (CSR_MSIX_FH_INT_CAUSES_AD and CSR_MSIX_HW_INT_CAUSES_AD of iwlhw.h) with their
 * mask registers beside them, and the two IVAR tables, one byte per cause. */
#define CSR_MSIX_FH_INT_MASK_AD          0x2804
#define CSR_MSIX_HW_INT_MASK_AD          0x280C
#define CSR_MSIX_RX_IVAR_AD_REG          0x2880
#define CSR_MSIX_IVAR_AD_REG             0x2890
#define CSR_MSIX_RX_IVAR(cause)          (CSR_MSIX_RX_IVAR_AD_REG + (cause))
#define CSR_MSIX_IVAR(cause)             (CSR_MSIX_IVAR_AD_REG + (cause))

/* The causes of the flow handler's register (iwl-csr.h:613-629): the receive queues are bits 0-15
 * (MSIX_FH_INT_CAUSES_Q(q) is q, MSIX_FH_INT_CAUSES_DATA_QUEUE the sixteen of them), then the two
 * DMA channels the host loads through and the two status causes */
#define MSIX_FH_INT_CAUSES_Q(q)          IWL_BIT(q)
#define MSIX_FH_INT_CAUSES_DATA_QUEUE    0xFFFF
#define MSIX_FH_INT_CAUSES_D2S_CH0_NUM   IWL_BIT(16)
#define MSIX_FH_INT_CAUSES_D2S_CH1_NUM   IWL_BIT(17)
#define MSIX_FH_INT_CAUSES_S2D           IWL_BIT(19)
#define MSIX_FH_INT_CAUSES_FH_ERR        IWL_BIT(21)

/* The causes of the hardware's register (iwl-csr.h:633-647): CSR_INT's numbers for most of them
 * (ALIVE 0, WAKEUP 1, RESET_DONE 2, CT_KILL 6, RF_KILL 7, SCD 26, FH_TX 27, HW_ERR 29; WAKEUP
 * shares bit 1 with IML), but PERIODIC is bit 8 where CSR_INT's RX_PERIODIC is 28, SW_ERR is bit 5
 * on BZ and later (MSIX_HW_INT_CAUSES_REG_SW_ERR is the earlier number, 25), TOP_FATAL_ERR is
 * bit 3, which is SW_RX's number in CSR_INT, and HAP is bit 30, which CSR_INT does not name */
#define MSIX_HW_INT_CAUSES_REG_ALIVE         IWL_BIT(0)
#define MSIX_HW_INT_CAUSES_REG_WAKEUP        IWL_BIT(1)
#define MSIX_HW_INT_CAUSES_REG_RESET_DONE    IWL_BIT(2)
#define MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR IWL_BIT(3)
#define MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ     IWL_BIT(5)
#define MSIX_HW_INT_CAUSES_REG_CT_KILL       IWL_BIT(6)
#define MSIX_HW_INT_CAUSES_REG_RF_KILL       IWL_BIT(7)
#define MSIX_HW_INT_CAUSES_REG_PERIODIC      IWL_BIT(8)
#define MSIX_HW_INT_CAUSES_REG_SW_ERR        IWL_BIT(25)
#define MSIX_HW_INT_CAUSES_REG_SCD           IWL_BIT(26)
#define MSIX_HW_INT_CAUSES_REG_FH_TX         IWL_BIT(27)
#define MSIX_HW_INT_CAUSES_REG_HW_ERR        IWL_BIT(29)
#define MSIX_HW_INT_CAUSES_REG_HAP           IWL_BIT(30)

/* The IVAR byte (iwl-csr.h:649-651): its low nibble is the vector the cause raises, and
 * MSIX_NON_AUTO_CLEAR_CAUSE keeps the cause from clearing itself when its vector serves other
 * causes too; the reference sets it on every cause it maps (pcie/trans.c:1091, 1129-1131) */
#define MSIX_NON_AUTO_CLEAR_CAUSE         0x80

/* One cause of the mapping: the mask register its enable bit lives in and the bit (the
 * iwl_causes_list of pcie/trans.c:1034-1038 with IWL_CAUSE) */
typedef struct _IWL_MSIX_CAUSE
{
    unsigned int Register;
    unsigned int Bit;
} IWL_MSIX_CAUSE, *PIWL_MSIX_CAUSE;

/* Every cause the reference maps to the default vector (causes_list_common, pcie/trans.c:1049-1064,
 * and the BZ family's SW_ERR, causes_list_bz:1071-1073): the flow handler's four, then the
 * hardware's eleven and SW_ERR.  The order is the reference's */
static const IWL_MSIX_CAUSE IwlMsixNonRxCauses[] = {
    { CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_D2S_CH0_NUM },
    { CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_D2S_CH1_NUM },
    { CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_S2D },
    { CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_FH_ERR },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_ALIVE },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_WAKEUP },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_RESET_DONE },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_CT_KILL },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_RF_KILL },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_PERIODIC },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_SCD },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_FH_TX },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_HW_ERR },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_HAP },
    { CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ },
};
#define IWL_MSIX_NON_RX_COUNT            (sizeof(IwlMsixNonRxCauses) / sizeof(IwlMsixNonRxCauses[0]))

/* The IVAR entry of a cause (IWL_CAUSE, pcie/trans.c:1041-1047): the cause's bit number counted
 * from 16 in the hardware's table (16-47, the CSR_INT bit numbers 0-31) and from 0 in the flow
 * handler's (0-15, its own bits 16-31), the receive queues having their own table (CSR_MSIX_RX_IVAR).
 * Bit is one bit set */
static inline
unsigned int
IwlMsixIvarAddress(
    unsigned int Register,
    unsigned int Bit)
{
    unsigned int Number = 0;

    while ((Bit >> Number) != 1)
        Number++;
    return Register == CSR_MSIX_FH_INT_MASK_AD ? Number - 16 : Number + 16;
}

/* The IVAR byte of a cause on Vector with the no-auto-clear nibble, as the reference writes every
 * cause it maps to the default vector (iwl_pcie_map_non_rx_causes:1091, iwl_pcie_map_rx_causes
 * with the first queue sharing the vector:1129-1131) */
static inline
unsigned char
IwlMsixIvarValue(
    unsigned int Vector)
{
    return (unsigned char)(Vector | MSIX_NON_AUTO_CLEAR_CAUSE);
}

/* The enabled causes after the mapping, as the reference keeps them (fh_init_mask and hw_init_mask,
 * the mask registers read back inverted: pcie/trans.c:1177-1180): receive queue 0 and every
 * non-receive cause in the flow handler's register, every non-receive cause in the hardware's.
 * A cause is enabled when its bit is UNSET in the mask register (pcie/internal.h:972-974), so the
 * registers are written the complement of these */
static inline
unsigned int
IwlMsixFhInit(
    void)
{
    unsigned int i, Enabled = MSIX_FH_INT_CAUSES_Q(0);

    for (i = 0; i < IWL_MSIX_NON_RX_COUNT; i++)
        if (IwlMsixNonRxCauses[i].Register == CSR_MSIX_FH_INT_MASK_AD)
            Enabled |= IwlMsixNonRxCauses[i].Bit;
    return Enabled;
}

static inline
unsigned int
IwlMsixHwInit(
    void)
{
    unsigned int i, Enabled = 0;

    for (i = 0; i < IWL_MSIX_NON_RX_COUNT; i++)
        if (IwlMsixNonRxCauses[i].Register == CSR_MSIX_HW_INT_MASK_AD)
            Enabled |= IwlMsixNonRxCauses[i].Bit;
    return Enabled;
}

/* The enabled sets for the driver's phase, named by the CSR_INT mask the MSI mode would carry
 * (IwlEnableInterrupts): the radio switch alone at the hardware start (iwl_enable_rfkill_int,
 * pcie/internal.h:1085-1097: the flow handler's causes all masked, RF_KILL alone enabled), the
 * load (iwl_enable_fw_load_int_ctx_info:1030-1047: ALIVE alone in the hardware's register, every
 * flow handler cause "to get the ALIVE notification"), and the runtime (both init sets,
 * _iwl_enable_interrupts:969-983).  A mask the driver does not use takes the runtime's */
static inline
void
IwlMsixEnabledSets(
    unsigned int Mask,
    unsigned int *Hw,
    unsigned int *Fh)
{
    if (Mask == CSR_INT_BIT_RF_KILL)
    {
        *Hw = MSIX_HW_INT_CAUSES_REG_RF_KILL;
        *Fh = 0;
    }
    else if (Mask == CSR_INT_LOAD_MASK)
    {
        *Hw = MSIX_HW_INT_CAUSES_REG_ALIVE;
        *Fh = IwlMsixFhInit();
    }
    else
    {
        *Hw = IwlMsixHwInit();
        *Fh = IwlMsixFhInit();
    }
}

/* What the service routine acknowledges in the flow handler's register (inta_fh_msk,
 * pcie/rx.c:2280-2289 with the first queue sharing the vector): every cause but the receive data
 * queue bits, and queue 0 among them because the default vector serves it; the other queues'
 * bits belong to their own vectors' handlers.  The hardware's register is acknowledged whole */
static inline
unsigned int
IwlMsixFhAckMask(
    void)
{
    return ~(unsigned int)MSIX_FH_INT_CAUSES_DATA_QUEUE | MSIX_FH_INT_CAUSES_Q(0);
}

/* The two cause registers as the layout of CSR_INT (pcie/rx.c iwl_pcie_irq_msix_handler: the
 * hardware's causes with CSR_INT's numbers are read as they are, 2427-2495 (ALIVE, WAKEUP,
 * RESET_DONE, CT_KILL, RF_KILL, SCD, FH_TX, HW_ERR), while its PERIODIC is bit 8 and CSR_INT's
 * RX_PERIODIC bit 28 (iwl-csr.h:639, 198); SW_ERR is BZ's bit 5 there, 2382-2386, and
 * iwl_trans_pcie_sync_nmi reads the same bit for this family, pcie/trans.c:3620-3625; TOP_FATAL_ERR
 * is a fatal error the reference reports and resets on, 2373-2381, so it counts as HW_ERR here;
 * the flow handler's queue 0 is the receive path (FH_RX, "Rx DMA, cmd responses", iwl-csr.h:196),
 * its two load channels are FH_TX ("Tx DMA FH_INT[1:0]", iwl-csr.h:200), and FH_ERR is reported as
 * a uCode error with SW_ERR, 2390-2392; S2D and HAP are mapped and enabled but never acted on, and
 * stay out).  Bits 4, 9-25, 28 and 31 of the hardware's word name no cause on this family and stay
 * out as well */
static inline
unsigned int
IwlMsixCauses(
    unsigned int Fh,
    unsigned int Hw)
{
    unsigned int Causes = Hw & (MSIX_HW_INT_CAUSES_REG_ALIVE | MSIX_HW_INT_CAUSES_REG_WAKEUP |
                                MSIX_HW_INT_CAUSES_REG_RESET_DONE | MSIX_HW_INT_CAUSES_REG_CT_KILL |
                                MSIX_HW_INT_CAUSES_REG_RF_KILL | MSIX_HW_INT_CAUSES_REG_SCD |
                                MSIX_HW_INT_CAUSES_REG_FH_TX | MSIX_HW_INT_CAUSES_REG_HW_ERR);

    if (Hw & MSIX_HW_INT_CAUSES_REG_PERIODIC)
        Causes |= CSR_INT_BIT_RX_PERIODIC;
    if (Hw & MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ)
        Causes |= CSR_INT_BIT_SW_ERR;
    if (Hw & MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR)
        Causes |= CSR_INT_BIT_HW_ERR;
    if (Fh & MSIX_FH_INT_CAUSES_Q(0))
        Causes |= CSR_INT_BIT_FH_RX;
    if (Fh & (MSIX_FH_INT_CAUSES_D2S_CH0_NUM | MSIX_FH_INT_CAUSES_D2S_CH1_NUM))
        Causes |= CSR_INT_BIT_FH_TX;
    if (Fh & MSIX_FH_INT_CAUSES_FH_ERR)
        Causes |= CSR_INT_BIT_SW_ERR;
    return Causes;
}
