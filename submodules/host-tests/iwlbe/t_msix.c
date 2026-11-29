/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The MSI-X tables' pure logic (iwlmsix.h): the IVAR entry and byte of every cause the
 *              reference maps, the enabled sets of each phase, the acknowledgement mask, and the
 *              translation of the two cause registers into the layout of CSR_INT, against the
 *              reference's numbers
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t UCHAR;
typedef uint16_t USHORT;
typedef uint32_t ULONG;
typedef uint64_t ULONG64;
typedef UCHAR BOOLEAN;
typedef ULONG *PULONG;
typedef void VOID;
#define TRUE 1
#define FALSE 0
#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwlhw.h"
#include "iwlmsix.h"

C_ASSERT(CSR_MSIX_FH_INT_CAUSES_AD == 0x2800 && CSR_MSIX_FH_INT_MASK_AD == 0x2804);
C_ASSERT(CSR_MSIX_HW_INT_CAUSES_AD == 0x2808 && CSR_MSIX_HW_INT_MASK_AD == 0x280C);
C_ASSERT(CSR_MSIX_RX_IVAR(0) == 0x2880 && CSR_MSIX_IVAR(0) == 0x2890 && CSR_MSIX_IVAR(16) == 0x28A0);
/* the reference's mode bit of UREG_CHICK beside the MSI one */
C_ASSERT(UREG_CHICK_MSI_ENABLE == 0x01000000 && UREG_CHICK_MSIX_ENABLE == 0x02000000);
/* the table: the flow handler's four causes and the hardware's twelve (causes_list_common and
 * causes_list_bz, pcie/trans.c:1049-1073) */
C_ASSERT(IWL_MSIX_NON_RX_COUNT == 16);
/* the driver's MSI load mask the MSI-X phases are named by */
C_ASSERT(CSR_INT_LOAD_MASK == (CSR_INT_BIT_ALIVE | CSR_INT_BIT_FH_RX));

static void TestIvarAddresses(void)
{
    unsigned int i, Address, Other;
    unsigned int Seen[48];

    /* the IVAR entry of a cause, as IWL_CAUSE counts it (pcie/trans.c:1041-1047): the flow
     * handler's from 0 (its bits 16-31), the hardware's from 16 (the CSR_INT bit numbers 0-31,
     * so the table runs to 47) */
    assert(IwlMsixIvarAddress(CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_D2S_CH0_NUM) == 0);
    assert(IwlMsixIvarAddress(CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_D2S_CH1_NUM) == 1);
    assert(IwlMsixIvarAddress(CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_S2D) == 3);
    assert(IwlMsixIvarAddress(CSR_MSIX_FH_INT_MASK_AD, MSIX_FH_INT_CAUSES_FH_ERR) == 5);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_ALIVE) == 16);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_WAKEUP) == 17);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_RESET_DONE) == 18);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR) == 19);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ) == 21);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_CT_KILL) == 22);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_RF_KILL) == 23);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_PERIODIC) == 24);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_SCD) == 42);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_FH_TX) == 43);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_HW_ERR) == 45);
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_HAP) == 46);
    /* the pre-BZ SW_ERR number would be 41 */
    assert(IwlMsixIvarAddress(CSR_MSIX_HW_INT_MASK_AD, MSIX_HW_INT_CAUSES_REG_SW_ERR) == 41);

    /* the table in the reference's order: the flow handler's four first, then the hardware's
     * eleven common causes and BZ's SW_ERR last */
    assert(IwlMsixNonRxCauses[0].Register == CSR_MSIX_FH_INT_MASK_AD && IwlMsixNonRxCauses[0].Bit == MSIX_FH_INT_CAUSES_D2S_CH0_NUM);
    assert(IwlMsixNonRxCauses[1].Register == CSR_MSIX_FH_INT_MASK_AD && IwlMsixNonRxCauses[1].Bit == MSIX_FH_INT_CAUSES_D2S_CH1_NUM);
    assert(IwlMsixNonRxCauses[2].Register == CSR_MSIX_FH_INT_MASK_AD && IwlMsixNonRxCauses[2].Bit == MSIX_FH_INT_CAUSES_S2D);
    assert(IwlMsixNonRxCauses[3].Register == CSR_MSIX_FH_INT_MASK_AD && IwlMsixNonRxCauses[3].Bit == MSIX_FH_INT_CAUSES_FH_ERR);
    assert(IwlMsixNonRxCauses[4].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[4].Bit == MSIX_HW_INT_CAUSES_REG_ALIVE);
    assert(IwlMsixNonRxCauses[5].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[5].Bit == MSIX_HW_INT_CAUSES_REG_WAKEUP);
    assert(IwlMsixNonRxCauses[6].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[6].Bit == MSIX_HW_INT_CAUSES_REG_RESET_DONE);
    assert(IwlMsixNonRxCauses[7].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[7].Bit == MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR);
    assert(IwlMsixNonRxCauses[8].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[8].Bit == MSIX_HW_INT_CAUSES_REG_CT_KILL);
    assert(IwlMsixNonRxCauses[9].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[9].Bit == MSIX_HW_INT_CAUSES_REG_RF_KILL);
    assert(IwlMsixNonRxCauses[10].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[10].Bit == MSIX_HW_INT_CAUSES_REG_PERIODIC);
    assert(IwlMsixNonRxCauses[11].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[11].Bit == MSIX_HW_INT_CAUSES_REG_SCD);
    assert(IwlMsixNonRxCauses[12].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[12].Bit == MSIX_HW_INT_CAUSES_REG_FH_TX);
    assert(IwlMsixNonRxCauses[13].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[13].Bit == MSIX_HW_INT_CAUSES_REG_HW_ERR);
    assert(IwlMsixNonRxCauses[14].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[14].Bit == MSIX_HW_INT_CAUSES_REG_HAP);
    assert(IwlMsixNonRxCauses[15].Register == CSR_MSIX_HW_INT_MASK_AD && IwlMsixNonRxCauses[15].Bit == MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ);

    /* every entry lands in its own table, the flow handler's below 16 and the hardware's from 16
     * to 47, each at its own entry, and every bit is one bit */
    memset(Seen, 0, sizeof(Seen));
    for (i = 0; i < IWL_MSIX_NON_RX_COUNT; i++)
    {
        assert(IwlMsixNonRxCauses[i].Register == CSR_MSIX_FH_INT_MASK_AD ||
               IwlMsixNonRxCauses[i].Register == CSR_MSIX_HW_INT_MASK_AD);
        assert(IwlMsixNonRxCauses[i].Bit && (IwlMsixNonRxCauses[i].Bit & (IwlMsixNonRxCauses[i].Bit - 1)) == 0);
        Address = IwlMsixIvarAddress(IwlMsixNonRxCauses[i].Register, IwlMsixNonRxCauses[i].Bit);
        if (IwlMsixNonRxCauses[i].Register == CSR_MSIX_FH_INT_MASK_AD)
            assert(Address < 16);
        else
            assert(Address >= 16 && Address < 48);
        assert(!Seen[Address]);
        Seen[Address] = 1;
        /* the hardware's causes that share CSR_INT's numbers count from the same bit */
        if (IwlMsixNonRxCauses[i].Register == CSR_MSIX_HW_INT_MASK_AD)
        {
            Other = 0;
            while ((IwlMsixNonRxCauses[i].Bit >> Other) != 1)
                Other++;
            assert(Address == Other + 16);
        }
    }
    /* entries the reference leaves out: the flow handler's 2 and 4, the hardware's 20 (bit 4),
     * 25 (bit 9), 27 (bit 11), 29 (bit 13), 41 (bit 25) and 47 (bit 31) */
    assert(!Seen[2] && !Seen[4] && !Seen[20] && !Seen[25] && !Seen[27] && !Seen[29] && !Seen[41] && !Seen[47]);
    printf("msix: the IVAR entries are the reference's, each cause its own\n");
}

static void TestIvarValue(void)
{
    /* the vector in the low nibble with the no-auto-clear nibble, as every mapped cause gets it */
    assert(IwlMsixIvarValue(0) == 0x80);
    assert(IwlMsixIvarValue(1) == 0x81);
    printf("msix: the IVAR byte carries the vector and the no-auto-clear nibble\n");
}

static void TestEnabledSets(void)
{
    unsigned int Hw, Fh;
    const unsigned int FhInit = MSIX_FH_INT_CAUSES_Q(0) | MSIX_FH_INT_CAUSES_D2S_CH0_NUM |
                                MSIX_FH_INT_CAUSES_D2S_CH1_NUM | MSIX_FH_INT_CAUSES_S2D |
                                MSIX_FH_INT_CAUSES_FH_ERR;
    const unsigned int HwInit = MSIX_HW_INT_CAUSES_REG_ALIVE | MSIX_HW_INT_CAUSES_REG_WAKEUP |
                                MSIX_HW_INT_CAUSES_REG_RESET_DONE | MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR |
                                MSIX_HW_INT_CAUSES_REG_CT_KILL | MSIX_HW_INT_CAUSES_REG_RF_KILL |
                                MSIX_HW_INT_CAUSES_REG_PERIODIC | MSIX_HW_INT_CAUSES_REG_SCD |
                                MSIX_HW_INT_CAUSES_REG_FH_TX | MSIX_HW_INT_CAUSES_REG_HW_ERR |
                                MSIX_HW_INT_CAUSES_REG_HAP | MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ;

    /* the init sets: receive queue 0 and the flow handler's four, the hardware's twelve */
    assert(IwlMsixFhInit() == FhInit);
    assert(IwlMsixHwInit() == HwInit);
    assert(IwlMsixFhInit() == 0x002B0001U);
    assert(IwlMsixHwInit() == 0x6C0001EFU);

    /* the hardware start: the radio switch alone, the flow handler's causes all masked
     * (iwl_enable_rfkill_int, pcie/internal.h:1085-1097) */
    IwlMsixEnabledSets(CSR_INT_BIT_RF_KILL, &Hw, &Fh);
    assert(Hw == MSIX_HW_INT_CAUSES_REG_RF_KILL && Fh == 0);
    /* the load: ALIVE alone in the hardware's register, every flow handler cause to get the ALIVE
     * notification (iwl_enable_fw_load_int_ctx_info:1030-1047) */
    IwlMsixEnabledSets(CSR_INT_LOAD_MASK, &Hw, &Fh);
    assert(Hw == MSIX_HW_INT_CAUSES_REG_ALIVE && Fh == FhInit);
    /* the runtime: both init sets (_iwl_enable_interrupts:969-983) */
    IwlMsixEnabledSets(CSR_INT_RUNTIME_MASK, &Hw, &Fh);
    assert(Hw == HwInit && Fh == FhInit);
    /* a mask the driver does not use takes the runtime's */
    IwlMsixEnabledSets(CSR_INT_BIT_RF_KILL | CSR_INT_BIT_CT_KILL, &Hw, &Fh);
    assert(Hw == HwInit && Fh == FhInit);

    /* the words written, the complement: a cause enabled when its bit is unset (pcie/internal.h:972-974) */
    IwlMsixEnabledSets(CSR_INT_LOAD_MASK, &Hw, &Fh);
    assert((~Hw & MSIX_HW_INT_CAUSES_REG_ALIVE) == 0);
    assert(~Hw & MSIX_HW_INT_CAUSES_REG_RF_KILL);
    assert(~Hw & MSIX_HW_INT_CAUSES_REG_HW_ERR);
    assert((~Fh & MSIX_FH_INT_CAUSES_Q(0)) == 0);
    assert((~Fh & MSIX_FH_INT_CAUSES_D2S_CH0_NUM) == 0);
    assert(~Fh & MSIX_FH_INT_CAUSES_Q(1));
    assert(~Fh & MSIX_FH_INT_CAUSES_Q(15));
    IwlMsixEnabledSets(CSR_INT_BIT_RF_KILL, &Hw, &Fh);
    assert(~Fh == 0xFFFFFFFFU && (~Hw & MSIX_HW_INT_CAUSES_REG_RF_KILL) == 0 && (~Hw & MSIX_HW_INT_CAUSES_REG_ALIVE));
    printf("msix: the enabled sets are the reference's, per phase, written inverted\n");
}

static void TestAckMask(void)
{
    /* everything but the receive data queue bits, and queue 0 among them (inta_fh_msk,
     * pcie/rx.c:2280-2289 with the first queue sharing the vector) */
    assert(IwlMsixFhAckMask() == 0xFFFF0001U);
    assert(IwlMsixFhAckMask() == (~(unsigned int)MSIX_FH_INT_CAUSES_DATA_QUEUE | MSIX_FH_INT_CAUSES_Q(0)));
    /* the load's channels and the status causes are acknowledged, the other queues are not */
    assert((IwlMsixFhAckMask() & (MSIX_FH_INT_CAUSES_D2S_CH0_NUM | MSIX_FH_INT_CAUSES_D2S_CH1_NUM |
                                  MSIX_FH_INT_CAUSES_S2D | MSIX_FH_INT_CAUSES_FH_ERR)) != 0);
    assert((IwlMsixFhAckMask() & (MSIX_FH_INT_CAUSES_Q(1) | MSIX_FH_INT_CAUSES_Q(15))) == 0);
    /* the acknowledgement of a word with the other queues' bits standing leaves those alone */
    assert((0x0001FFFFU & IwlMsixFhAckMask()) == 0x00010001U);
    printf("msix: the flow handler's acknowledgement mask keeps the other queues' bits\n");
}

static void TestCauses(void)
{
    const unsigned int HwKept = MSIX_HW_INT_CAUSES_REG_ALIVE | MSIX_HW_INT_CAUSES_REG_WAKEUP |
                                MSIX_HW_INT_CAUSES_REG_RESET_DONE | MSIX_HW_INT_CAUSES_REG_CT_KILL |
                                MSIX_HW_INT_CAUSES_REG_RF_KILL | MSIX_HW_INT_CAUSES_REG_PERIODIC |
                                MSIX_HW_INT_CAUSES_REG_SCD | MSIX_HW_INT_CAUSES_REG_FH_TX |
                                MSIX_HW_INT_CAUSES_REG_HW_ERR;
    unsigned int All;

    /* nothing read: nothing */
    assert(IwlMsixCauses(0, 0) == 0);

    /* the hardware's causes keep CSR_INT's numbers, WAKEUP's bit 1 being IML's too */
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_ALIVE) == CSR_INT_BIT_ALIVE);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_WAKEUP) == CSR_INT_BIT_WAKEUP);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_RESET_DONE) == CSR_INT_BIT_RESET_DONE);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_CT_KILL) == CSR_INT_BIT_CT_KILL);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_RF_KILL) == CSR_INT_BIT_RF_KILL);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_PERIODIC) == CSR_INT_BIT_RX_PERIODIC);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_SCD) == CSR_INT_BIT_SCD);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_FH_TX) == CSR_INT_BIT_FH_TX);
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_HW_ERR) == CSR_INT_BIT_HW_ERR);
    assert(IwlMsixCauses(0, HwKept) == (CSR_INT_BIT_ALIVE | CSR_INT_BIT_WAKEUP | CSR_INT_BIT_RESET_DONE |
                                        CSR_INT_BIT_CT_KILL | CSR_INT_BIT_RF_KILL | CSR_INT_BIT_RX_PERIODIC |
                                        CSR_INT_BIT_SCD | CSR_INT_BIT_FH_TX | CSR_INT_BIT_HW_ERR));

    /* SW_ERR is bit 5 here and 25 in CSR_INT (pcie/rx.c:2382-2386 for BZ): bit 5 is no SW_RX,
     * and bit 3, TOP_FATAL_ERR, is the fatal error it is reported as, not CSR_INT's SW_RX */
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ) == CSR_INT_BIT_SW_ERR);
    assert(!(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ) & CSR_INT_BIT_SW_RX));
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR) == CSR_INT_BIT_HW_ERR);
    assert(!(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR) & CSR_INT_BIT_SW_RX));
    /* the pre-BZ number, 25, is not a cause of this family's word and stays out */
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_SW_ERR) == 0);
    /* HAP and the nameless bits 4, 9-24, 28 and 31 stay out */
    assert(IwlMsixCauses(0, MSIX_HW_INT_CAUSES_REG_HAP) == 0);
    assert(IwlMsixCauses(0, 0x91FFFE10U) == 0);
    assert(IwlMsixCauses(0, 0xFFFFFFFFU & ~(HwKept | MSIX_HW_INT_CAUSES_REG_SW_ERR_BZ |
                                           MSIX_HW_INT_CAUSES_REG_TOP_FATAL_ERR)) == 0);

    /* the flow handler's: queue 0 is the receive path, the two load channels are FH_TX, FH_ERR is
     * reported as a uCode error (pcie/rx.c:2324-2362, 2390-2392); S2D and the other queues stay out */
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_Q(0), 0) == CSR_INT_BIT_FH_RX);
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_D2S_CH0_NUM, 0) == CSR_INT_BIT_FH_TX);
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_D2S_CH1_NUM, 0) == CSR_INT_BIT_FH_TX);
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_FH_ERR, 0) == CSR_INT_BIT_SW_ERR);
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_S2D, 0) == 0);
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_Q(1) | MSIX_FH_INT_CAUSES_Q(15), 0) == 0);
    /* S2D, the other queues and the nameless bits 18, 20 and 24-31 */
    assert(IwlMsixCauses(0xFF1C8002U, 0) == 0);

    /* both words: the first interrupt of a load as the service routine reads it, ALIVE with the
     * notification's frames; and every cause standing */
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_Q(0), MSIX_HW_INT_CAUSES_REG_ALIVE) ==
           (CSR_INT_BIT_FH_RX | CSR_INT_BIT_ALIVE));
    assert(IwlMsixCauses(MSIX_FH_INT_CAUSES_D2S_CH0_NUM, MSIX_HW_INT_CAUSES_REG_ALIVE) ==
           (CSR_INT_BIT_FH_TX | CSR_INT_BIT_ALIVE));
    All = IwlMsixCauses(0xFFFFFFFFU, 0xFFFFFFFFU);
    assert(All == (CSR_INT_BIT_FH_RX | CSR_INT_BIT_FH_TX | CSR_INT_BIT_SW_ERR | CSR_INT_BIT_ALIVE |
                   CSR_INT_BIT_WAKEUP | CSR_INT_BIT_RESET_DONE | CSR_INT_BIT_HW_ERR | CSR_INT_BIT_CT_KILL |
                   CSR_INT_BIT_RF_KILL | CSR_INT_BIT_RX_PERIODIC | CSR_INT_BIT_SCD));
    assert(!(All & CSR_INT_BIT_SW_RX));
    /* the result is a subset of the runtime mask the worker knows and of SCD, which it only
     * logs: the receive path is serviced on every pass, not on SW_RX's bit */
    assert((All & ~(CSR_INT_RUNTIME_MASK | CSR_INT_BIT_SCD)) == 0);
    printf("msix: the cause registers translate into CSR_INT's layout as the reference handles them\n");
}

int main(void)
{
    TestIvarAddresses();
    TestIvarValue();
    TestEnabledSets();
    TestAckMask();
    TestCauses();
    printf("iwlbe.msix: tables and cause translation ok\n");
    return 0;
}
