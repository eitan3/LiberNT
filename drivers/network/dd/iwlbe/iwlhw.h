/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Device registers, DMA layouts and firmware command formats
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#define IWL_BIT(n)                      (1UL << (n))

/*
 * Sources of the definitions below (LICENSING.md rule 7: interfaces and data formats dictated
 * by function, re-declared from the Linux iwlwifi headers named per block; every one of them
 * is "GPL-2.0 OR BSD-3-Clause"; definitions only, no text copied):
 *   iwl-csr.h        the control and status registers of BAR0 and their bits
 *   iwl-prph.h       the peripheral (PRPH) registers reached through the HBUS window
 *   iwl-fh.h         the receive DMA engine (RFH)
 *   fw/file.h        the firmware image's TLV types and separators
 *   fw/api/ctxt-info-v2.h, fw/api/ctxt-info.h
 *                    the peripheral scratch and the context information the boot ROM reads
 *   fw/api/cmdhdr.h, commands.h, config.h, system.h, mac-cfg.h, phy-ctxt.h, scan.h, tx.h, rx.h,
 *   power.h, datapath.h, nvm-reg.h, binding.h, coex.h, reg.h
 *                    the command groups, the command ids and the command and notification layouts
 *   fw/api/alive.h   the ALIVE notification
 */

/* Control and status registers (BAR0): iwl-csr.h. CSR_GIO shares 0x03C with CSR_MAC_ADDR1_STRAP
 * and CSR_CTXT_INFO_BOOT_CTRL is CSR_HW_IF_CONFIG (the context info v2 boot control bit).
 * The four CSR_MAC_ADDR_* names are not in iwl-csr.h, which calls 0x030 CSR_EEPROM_GP and
 * 0x034 CSR_OTP_GP_REG and takes the station address from the NVM/OTP data instead: their
 * source is unverified. */
#define CSR_HW_IF_CONFIG                0x000
#define CSR_INT_COALESCING              0x004
#define CSR_INT                         0x008
#define CSR_INT_MASK                    0x00C
#define CSR_FH_INT_STATUS               0x010
#define CSR_GPIO_IN                     0x018
#define CSR_RESET                       0x020
#define CSR_GP_CNTRL                    0x024
#define CSR_HW_REV                      0x028
#define CSR_FUNC_SCRATCH                0x02C
#define CSR_MAC_ADDR0_OTP               0x030
#define CSR_MAC_ADDR1_OTP               0x034
#define CSR_MAC_ADDR0_STRAP             0x038
#define CSR_MAC_ADDR1_STRAP             0x03C
#define CSR_GIO                         0x03C
#define CSR_GP_UCODE                    0x048
#define CSR_GP_DRIVER                   0x050
#define CSR_UCODE_DRV_GP1               0x054
#define CSR_UCODE_DRV_GP1_SET           0x058
#define CSR_UCODE_DRV_GP1_CLR           0x05C
#define CSR_UCODE_DRV_GP2               0x060
#define CSR_MBOX_SET                    0x088
#define CSR_DRAM_INT_TBL_REG            0x0A0
#define CSR_HW_RF_ID                    0x09C
#define CSR_GIO_CHICKEN_BITS            0x100
#define CSR_CTXT_INFO_ADDR              0x118
#define CSR_IML_DATA_ADDR               0x120
#define CSR_IML_SIZE_ADDR               0x128
/* The ROM's answer to the image load; re-declared from Linux iwlwifi fw/api/ctxt-info-v2.h (GPL-2.0 OR BSD-3-Clause) */
#define CSR_IML_RESP_ADDR               0x12C
/* The hardware interrupt causes of the MSI-X block, readable in every interrupt mode (pcie/trans-gen2.c
 * iwl_pcie_spin_for_iml polls it; iwl-csr.h: CSR_MSIX_BASE 0x2000, CSR_MSIX_HW_INT_CAUSES_AD +0x808)
 * and the last LTR message the link saw (CSR_LTR_LAST_MSG, iwl-csr.h:105) */
#define CSR_MSIX_HW_INT_CAUSES_AD       0x2808
/* iwl-csr.h: CSR_MSIX_BASE 0x2000, CSR_MSIX_FH_INT_CAUSES_AD +0x800 */
#define CSR_MSIX_FH_INT_CAUSES_AD       0x2800
#define CSR_LTR_LAST_MSG                0x0DC

/* The PCI interrupt capabilities' message control (PCI Local Bus Specification 3.0, 6.8.1 and
 * 6.8.2; the same bits as drivers/bus/pci/pcidef.h PCI_MSI_FLAGS_ENABLE, PCI_MSIX_FLAGS_ENABLE
 * and PCI_MSIX_FLAGS_MASKALL): read back once to name the interrupt mode the bus really gave */
#define PCI_MSI_FLAGS_ENABLE            0x0001
#define PCI_MSIX_FLAGS_ENABLE           0x8000
#define PCI_MSIX_FLAGS_MASKALL          0x4000
#define CSR_MAC_SHADOW_REG_CTRL         0x0A8
#define CSR_DBG_HPET_MEM                0x240
#define CSR_DBG_LINK_PWR_MGMT           0x250
#define CSR_CTXT_INFO_BOOT_CTRL         0x000

/* The HBUS window onto the peripherals: iwl-csr.h (HBUS_TARG_*). A peripheral address goes out
 * as (address & 0x00FFFFFF) | (3 << 24), the AX210-and-later encoding of pcie/trans.c. */
#define HBUS_TARG_PRPH_WADDR            0x444
#define HBUS_TARG_PRPH_RADDR            0x448
#define HBUS_TARG_PRPH_WDAT             0x44C
#define HBUS_TARG_PRPH_RDAT             0x450
#define HBUS_TARG_WRPTR                 0x460
/* Device memory through the bus (iwl-csr.h:524-527, HBUS_BASE 0x400): the address, then the data
 * register read back, as the reference's iwl_trans_pcie_read_mem does (pcie/trans.c:2488-2507) */
#define HBUS_TARG_MEM_RADDR              0x40C
#define HBUS_TARG_MEM_RDAT               0x41C

/* The receive DMA engine is the firmware's to configure on this family: the host hands it the
 * rings through the peripheral scratch and the context information (pcie/ctxt-info-v2.c:187-188
 * and 267-268) and writes no receive register (pcie/rx.c iwl_pcie_gen2_rx_init: "We don't configure
 * the RFH"). Of iwl-fh.h (GPL-2.0 OR BSD-3-Clause) the alive wait reads the status register as
 * the AX210 family addresses it (iwl-fh.h:380-384), reached with the umac offset like every UMAC
 * peripheral: bit 31 is the receive-DMA idle bit the reference polls when it stops the receive DMA
 * (pcie/rx.c iwl_pcie_rx_stop), bits 29 and 30 the RBD-fetch and SRAM-to-DRAM idle bits of the
 * same definition, logged raw by the alive wait once the host has restocked. The reference reads
 * no other receive-queue register on this family and never reads the free ring's index registers
 * (RFH_Q_FRBDCB_WIDX/RIDX, iwl-fh.h:334-341), which it writes only in the multi-queue init of
 * the non-gen2 families (pcie/rx.c iwl_pcie_rx_mq_hw_init:947-948, from iwl_pcie_rx_init:1177);
 * the configuration dump below (IwlLogRfhRegs) reads them for the log and writes none. */
#define RFH_GEN_STATUS_AX210            0xA07824
#define RFH_GEN_STATUS_RBD_FETCH_IDLE   IWL_BIT(29)
#define RFH_GEN_STATUS_SRAM_DMA_IDLE    IWL_BIT(30)
#define RFH_GEN_STATUS_RXF_DMA_IDLE     IWL_BIT(31)
/* The receive engine's configuration registers, re-declared from iwl-fh.h (GPL-2.0 OR BSD-3-Clause)
 * for the dump of the alive wait (IwlLogRfhRegs): the queue enable word and the two configuration
 * words the host programs on the non-gen2 families at the end of iwl_pcie_rx_mq_hw_init
 * (pcie/rx.c:961-981), the queue's three 64-bit base addresses and its index registers
 * (iwl-fh.h:331-352), read with the umac offset like every UMAC peripheral (iwl-trans.h:1033-1036).
 * The header names an AX210 address only for the status word and the DMA configuration word
 * (iwl-fh.h:381, 388), and the two relocations differ (-0x1fe4 and -0x1fa0), so no other AX210
 * address follows from them: the enable and the general configuration words are read at the
 * header's only address, and a word the card does not answer reads 0xbad0f1f2 and is logged as
 * is. The high dword of a 64-bit register sits at the low one's address + 4 (the LSB/MSB pairs of
 * iwl-prph.h:323-324). The queue registers exist per queue (RFH_Q_*(q), iwl-fh.h:332-352); the
 * driver runs queue 0 and dumps queue 1 beside it. iwl-fh.h has no used-ring read index register
 * (the host resets FRBDCB_WIDX, FRBDCB_RIDX and URBDCB_WIDX only, pcie/rx.c:947-949), so none
 * is read. */
#define RFH_RXF_RXQ_ACTIVE              0xA0980C
#define RFH_GEN_CFG                     0xA09800
#define RFH_RXF_DMA_CFG_AX210           0xA07880
#define RFH_Q0_FRBDCB_BA_LSB            0xA08000
#define RFH_Q_FRBDCB_BA_LSB(q)          (RFH_Q0_FRBDCB_BA_LSB + (q) * 8)
#define RFH_Q0_FRBDCB_WIDX              0xA08080
#define RFH_Q_FRBDCB_WIDX(q)            (RFH_Q0_FRBDCB_WIDX + (q) * 4)
#define RFH_Q0_FRBDCB_RIDX              0xA080C0
#define RFH_Q_FRBDCB_RIDX(q)            (RFH_Q0_FRBDCB_RIDX + (q) * 4)
#define RFH_Q0_URBDCB_BA_LSB            0xA08100
#define RFH_Q_URBDCB_BA_LSB(q)          (RFH_Q0_URBDCB_BA_LSB + (q) * 8)
#define RFH_Q0_URBDCB_WIDX              0xA08180
#define RFH_Q_URBDCB_WIDX(q)            (RFH_Q0_URBDCB_WIDX + (q) * 4)
#define RFH_Q0_URBD_STTS_WPTR_LSB       0xA08200
#define RFH_Q_URBD_STTS_WPTR_LSB(q)     (RFH_Q0_URBD_STTS_WPTR_LSB + (q) * 8)
/* The free ring's write-index trigger in CSR space, re-declared from iwl-fh.h (GPL-2.0 OR
 * BSD-3-Clause, iwl-fh.h:337): the write path of the families before BZ writes the count there
 * (pcie/rx.c iwl_pcie_rxq_inc_wr_ptr:200-202) where the later families write HBUS_TARG_WRPTR; the
 * alive wait's second pointer write writes it once, the count alone, and reads it back without the
 * NIC-access hold, to see whether the register answers on this family */
#define RFH_Q0_FRBDCB_WIDX_TRG           0x1C80


/* Bits of the registers above: iwl-csr.h (CSR_HW_IF_CONFIG_REG_*, CSR_RESET_LINK_PWR_MGMT_DISABLED,
 * CSR_MBOX_SET_REG_OS_ALIVE, CSR_GIO_*, CSR_DBG_HPET_MEM_REG_VAL, CSR_FUNC_SCRATCH_INIT_VALUE) and
 * fw/api/ctxt-info-v2.h (CSR_AUTO_FUNC_BOOT_ENA). NIC_READY is the reference's PCI_OWN_SET bit
 * (the ownership handshake), PREPARE its WAKE_ME bit. */
#define CSR_HW_IF_CONFIG_NIC_READY      IWL_BIT(22)
#define CSR_HW_IF_CONFIG_PREPARE        IWL_BIT(27)
#define CSR_HW_IF_CONFIG_HAP_WAKE       IWL_BIT(19)
#define CSR_AUTO_FUNC_BOOT_ENA          IWL_BIT(1)
#define CSR_MBOX_SET_OS_ALIVE           IWL_BIT(5)
#define CSR_DBG_LINK_PWR_MGMT_DISCON    IWL_BIT(31)
#define CSR_GIO_L0S_DISABLED            IWL_BIT(1)
#define CSR_GIO_CHICKEN_DIS_L0S_TIMER   IWL_BIT(23)
#define CSR_DBG_HPET_MEM_VALUE          0xFFFF0000
#define CSR_FUNC_SCRATCH_INIT           0x01010101
#define CSR_MAC_SHADOW_ALL              0x800FFFFF

/* GP_CNTRL: iwl-csr.h. The BZ-family bits (MAC_INIT, ROM_START, MAC_STATUS, BZ_MAC_ACCESS_REQ,
 * SW_RESET) are the ones the reference uses for this family; RFKILL set means the radio is on
 * (the reference's iwl_is_rfkill_set inverts it). */
#define CSR_GP_CNTRL_MAC_CLOCK_READY    IWL_BIT(0)
#define CSR_GP_CNTRL_INIT_DONE          IWL_BIT(2)
#define CSR_GP_CNTRL_BZ_MAC_INIT        IWL_BIT(6)
#define CSR_GP_CNTRL_BZ_ROM_START       IWL_BIT(7)
#define CSR_GP_CNTRL_MAC_STATUS         IWL_BIT(20)
#define CSR_GP_CNTRL_BZ_MAC_ACCESS_REQ  IWL_BIT(21)
#define CSR_GP_CNTRL_RFKILL             IWL_BIT(27)
#define CSR_GP_CNTRL_BZ_SW_RESET        IWL_BIT(31)

/* CSR_UCODE_DRV_GP1 bits (iwl-csr.h: CSR_UCODE_DRV_GP1_BIT_MAC_SLEEP, _CMD_BLOCKED) and the
 * interrupt causes (iwl-csr.h CSR_INT_BIT_*): ALIVE is bit 0, SW_ERR bit 25, HW_ERR bit 29. */
#define CSR_UCODE_SW_BIT_RFKILL         IWL_BIT(1)
#define CSR_UCODE_DRV_GP1_CMD_BLOCKED   IWL_BIT(2)

#define CSR_INT_BIT_FH_RX               IWL_BIT(31)
#define CSR_INT_BIT_HW_ERR              IWL_BIT(29)
#define CSR_INT_BIT_RX_PERIODIC         IWL_BIT(28)
#define CSR_INT_BIT_FH_TX               IWL_BIT(27)
#define CSR_INT_BIT_SCD                 IWL_BIT(26)
#define CSR_INT_BIT_SW_ERR              IWL_BIT(25)
#define CSR_INT_BIT_RF_KILL             IWL_BIT(7)
#define CSR_INT_BIT_CT_KILL             IWL_BIT(6)
#define CSR_INT_BIT_SW_RX               IWL_BIT(3)
#define CSR_INT_BIT_RESET_DONE          IWL_BIT(2)
#define CSR_INT_BIT_WAKEUP              IWL_BIT(1)
#define CSR_INT_BIT_ALIVE               IWL_BIT(0)
#define CSR_INT_RUNTIME_MASK            (CSR_INT_BIT_FH_RX | CSR_INT_BIT_HW_ERR | CSR_INT_BIT_FH_TX | \
                                         CSR_INT_BIT_SW_ERR | CSR_INT_BIT_RF_KILL | CSR_INT_BIT_SW_RX | \
                                         CSR_INT_BIT_WAKEUP | CSR_INT_BIT_RESET_DONE | CSR_INT_BIT_ALIVE | \
                                         CSR_INT_BIT_RX_PERIODIC | CSR_INT_BIT_CT_KILL)
#define CSR_INT_LOAD_MASK               (CSR_INT_BIT_ALIVE | CSR_INT_BIT_FH_RX)
/* The reference's masks in MSI mode, re-declared from iwl-csr.h:209-218 and pcie/internal.h
 * (definitions only): CSR_INI_SET_MASK is what _iwl_enable_interrupts writes to CSR_INT_MASK
 * (pcie/internal.h:969-971), after iwl_pcie_reset_ict at the hardware start (pcie/rx.c:2238, from
 * _iwl_trans_pcie_start_hw, pcie/trans.c:1382) and at the gen2 alive (trans-gen2.c:381-401).
 * During the load the handler's tail re-arms the load mask (pcie/rx.c:2147-2157): FH_TX alone
 * (iwl_enable_fw_load_int, pcie/internal.h:1016-1017) after an FH_TX cause, ALIVE | FH_RX
 * (iwl_enable_fw_load_int_ctx_info, pcie/internal.h:1045-1047, the same bits as
 * CSR_INT_LOAD_MASK) after an ALIVE or FH_RX cause.  CSR_INT_RUNTIME_MASK is CSR_INI_SET_MASK
 * and CT_KILL, which the reference leaves masked and still services (pcie/rx.c:2036-2040) */
#define CSR_INI_SET_MASK                (CSR_INT_BIT_FH_RX | CSR_INT_BIT_HW_ERR | CSR_INT_BIT_FH_TX | \
                                         CSR_INT_BIT_SW_ERR | CSR_INT_BIT_RF_KILL | CSR_INT_BIT_SW_RX | \
                                         CSR_INT_BIT_WAKEUP | CSR_INT_BIT_RESET_DONE | CSR_INT_BIT_ALIVE | \
                                         CSR_INT_BIT_RX_PERIODIC)
/* The interrupt-cause table's register (CSR_BASE+0x0A0, iwl-csr.h:89) and its bits (iwl-csr.h:465-467):
 * the table's address above bit 12 with these three, as iwl_pcie_reset_ict writes it (pcie/rx.c:2226-2234) */
#define CSR_DRAM_INT_TBL_ENABLE         IWL_BIT(31)
#define CSR_DRAM_INT_TBL_WRITE_POINTER  IWL_BIT(28)
#define CSR_DRAM_INT_TBL_WRAP_CHECK     IWL_BIT(27)
/* CSR_FH_INT_STATUS receive channels (iwl-csr.h:223-224): RX_CHNL1 bit 17, RX_CHNL0 bit 16; the
 * receive mask adds the high-priority bit 30 (iwl-csr.h:222, 228-230) */
#define CSR_FH_INT_BIT_RX_CHNL1         IWL_BIT(17)
#define CSR_FH_INT_BIT_RX_CHNL0         IWL_BIT(16)
#define CSR_FH_INT_RX_MASK              (IWL_BIT(30) | CSR_FH_INT_BIT_RX_CHNL1 | CSR_FH_INT_BIT_RX_CHNL0)
#define IWL_HOST_INT_TIMEOUT_DEF        0x40

/* The hardware revision and radio id decode: iwl-csr.h (CSR_HW_REV_TYPE at :310, CSR_HW_RF_ID_TYPE_FM
 * at :367) and iwl-config.h (IWL_CFG_MAC_TYPE_GL 0x47 at :477, IWL_CFG_RF_TYPE_FM 0x112 at :490).
 * CSR_HW_REV_STEP is this driver's own reading of bits 2-3: the reference keeps the step and dash
 * together in CSR_HW_REV_STEP_DASH (bits 0-3) and never derives the firmware name from them. */
#define CSR_HW_REV_TYPE(v)              (((v) & 0xFFF0) >> 4)
#define CSR_HW_REV_STEP(v)              (((v) & 0x000C) >> 2)
#define CSR_HW_RFID_TYPE(v)             (((v) & 0x0FFF000) >> 12)
#define CSR_HW_RFID_STEP(v)             (((v) & 0x0000F00) >> 8)
#define IWL_MAC_TYPE_GL                 0x47
#define IWL_RF_TYPE_FM                  0x112

/* Peripheral (PRPH) registers reached through HBUS_TARG_PRPH_*: iwl-prph.h (UREG_CHICK and its
 * MSI bit, UREG_DOORBELL_TO_ISR6 and its PNVM bit, UMAG_SB_CPU_1/2_STATUS). IWL_UMAC_PRPH_OFFSET is
 * the GL family's umac_prph_offset, which the reference adds through iwl_trans_read_umac_prph
 * (iwl-trans.h:1033-1036); every UMAC peripheral below is addressed with it. */
#define IWL_UMAC_PRPH_OFFSET            0x300000
#define UREG_CHICK                      0xA05C00
#define UREG_CHICK_MSI_ENABLE           IWL_BIT(24)
/* iwl-prph.h:457: the register's MSI-X mode bit, what iwl_pcie_conf_msix_hw writes to it in MSI-X mode
 * (pcie/trans.c:1153-1154) where the MSI mode writes bit 24 */
#define UREG_CHICK_MSIX_ENABLE          IWL_BIT(25)
#define UREG_DOORBELL_TO_ISR6           0xA05C04
#define UREG_DOORBELL_TO_ISR6_PNVM      IWL_BIT(20)
/* The power-down notifications the reference prints after the alive wait for AX210 and later
 * (mvm/fw.c:331-342): WFPM_ARC1_PD_NOTIFICATION (printed as WFPM_UMAC_PD_NOTIFICATION),
 * WFPM_LMAC2_PD_NOTIFICATION and SB_MODIFY_CFG_FLAG (printed as WFPM_AUTH_KEY_0) through
 * iwl_trans_read_umac_prph, CNVI_SCU_SEQ_DATA_DW9 through iwl_trans_read_prph with no offset;
 * WFPM_LMAC1_PD_NOTIFICATION is read the same UMAC way on the error path (mvm/fw.c:265-266,
 * 277). Addresses: iwl-prph.h:411 (ARC1), 541 (LMAC2), 410 (LMAC1), 399 (SB_MODIFY_CFG_FLAG),
 * 382 (CNVI_SCU_SEQ_DATA_DW9). Of their bits the tree defines only WFPM_LMAC2_PD_RE_READ
 * (bit 31) and SB_CFG_RESIDES_IN_ROM (0x80); the values are printed raw. */
#define WFPM_ARC1_PD_NOTIFICATION       0xA03044
#define WFPM_LMAC2_PD_NOTIFICATION      0xA033CC
#define WFPM_LMAC1_PD_NOTIFICATION      0xA0338C
#define SB_MODIFY_CFG_FLAG              0xA03088
#define CNVI_SCU_SEQ_DATA_DW9           0xA27488
/* The prph info mirrors (the page whose address the context information carries) are struct
 * iwl_prph_info of fw/api/ctxt-info-v2.h (GPL-2.0 OR BSD-3-Clause): the boot stage, the IPC
 * status and the sleep notification, written by the firmware. UREG_UCODE_LOAD_STATUS of
 * iwl-prph.h is not one of them: the driver writes it for the uCode in the old load flow only
 * (pcie/trans.c iwl_pcie_load_cpu_sections_8000) and the self-load path never touches it. */
#define IWL_PI_BOOT_STAGE               0
#define IWL_PI_IPC_STATUS               4
#define IWL_PI_SLEEP_NOTIF              8
#define UMAG_SB_CPU_1_STATUS            0xA038C0
#define UMAG_SB_CPU_2_STATUS            0xA038C4

/* Firmware file: the image magic (fw/file.h: IWL_TLV_UCODE_MAGIC 0x0a4c5749), the TLV type numbers
 * IWL_TLV_* (fw/file.h: MEM_DESC 7, FLAGS 18, SEC_RT 19, DEF_CALIB 22, PHY_SKU 23, NUM_OF_CPU 27,
 * ENABLED_CAPABILITIES 30, PAGING 32, CMD_VERSIONS 48, IML 52, HW_TYPE 58, PNVM_VERSION 62,
 * PNVM_SKU 64, PNVM_DATA 74) and the two section separators (fw/file.h:586-587); the fragmented
 * PNVM capability bit (fw/file.h:483) and the 64 DRAM map entries of a memory descriptor
 * (iwl-trans.h:470). The TLV start offset (88), the PNVM skip marker and the PHY chain positions
 * were not verified against a header in this pass. */
#define IWL_UCODE_MAGIC                 0x0A4C5749
#define IWL_UCODE_TLV_START             88
#define IWL_TLV_SEC_RT                  19
#define IWL_TLV_FLAGS                   18
#define IWL_TLV_DEF_CALIB               22
#define IWL_TLV_PHY_SKU                 23
#define IWL_TLV_NUM_OF_CPU              27
#define IWL_TLV_API_CHANGES_SET         29
#define IWL_TLV_ENABLED_CAPABILITIES    30
#define IWL_TLV_N_SCAN_CHANNELS         31
#define IWL_TLV_PAGING                  32
#define IWL_TLV_CMD_VERSIONS            48
#define IWL_TLV_IML                     52
#define IWL_TLV_HW_TYPE                 58
#define IWL_TLV_PNVM_VERSION            62
#define IWL_TLV_PNVM_SKU                64
#define IWL_TLV_PNVM_DATA               74
#define IWL_TLV_MEM_DESC                7
#define IWL_TLV_CURRENT_PC              68
#define IWL_SEC_CPU_SEPARATOR           0xFFFFCCCC
#define IWL_SEC_PAGING_SEPARATOR        0xAAAABBBB
#define IWL_PNVM_SKIP_SECTION           0xDDDDEEEE
#define IWL_CAPA_FRAGMENTED_PNVM        32
#define IWL_FW_PHY_CFG_TX_CHAIN_POS     16
#define IWL_FW_PHY_CFG_RX_CHAIN_POS     20
#define IWL_FW_MAX_SECTIONS             64
#define IWL_PNVM_MAX_CHUNKS             64
/* The image's table of program-counter registers (TLV IWL_TLV_CURRENT_PC of fw/file.h:104): entries
 * of a 32-byte name and a 32-bit peripheral address (struct iwl_pc_data of iwl-trans.h:615-618), the
 * addresses absolute (the UMAC ones already carry the family's umac offset) */
#define IWL_PC_NAME_LENGTH              32
#define IWL_PC_ENTRY_SIZE               (IWL_PC_NAME_LENGTH + 4)
#define IWL_PC_MAX                      16
/* The image's command-version table (TLV IWL_TLV_CMD_VERSIONS of fw/file.h): entries of four bytes
 * (IWL_FW_CMD_VERSION_ENTRY_SIZE, sizeof struct iwl_fw_cmd_version there: cmd, group, cmd_ver,
 * notif_ver); 99 is IWL_FW_CMD_VER_UNKNOWN, "not declared" (fw/file.h:1033). The shipped image
 * carries 244 entries; the legacy commands are declared under group 1 (IWL_GRP_LONG). */
#define IWL_FW_CMD_VER_UNKNOWN           99
#define IWL_FW_CMD_VERSION_ENTRY_SIZE    4
#define IWL_FW_CMD_VERSION_MAX           512

/* The boot structures as byte offsets, verified against the reference layouts:
 *  - the peripheral scratch (IWL_PS_*): struct iwl_prph_scratch_ctrl_cfg and iwl_prph_scratch of
 *    fw/api/ctxt-info-v2.h — version 0, control 8, pnvm 16, hwm 32, rbd 48, reduce_power 60, step 76,
 *    fseq_override 84, step_analog 88, dram 124; the DRAM map (fw/api/ctxt-info.h,
 *    iwl_context_info_dram_nonfseq) is umac_img[64], lmac_img[64], virtual_img[64], followed by
 *    IWL_NUM_DRAM_FSEQ_ENTRIES (8) fseq entries; the control flags are the reference's
 *    IWL_PRPH_SCRATCH_RB_SIZE_4K, _MTR_MODE, _MTR_FORMAT with IWL_PRPH_MTR_FORMAT_256B;
 *  - the context information (IWL_CI2_*): struct iwl_context_info_v2 of fw/api/ctxt-info-v2.h —
 *    prph_info 8, cr_head 16, tr_tail 24, cr_tail 32, mtr_base 52, mcr_base 60, mtr_size 68,
 *    mcr_size 70, prph_scratch 88, prph_scratch_size 96, 104 bytes in all. */
/* Context information handed to the boot ROM (gen3 layout) */
#define IWL_CI_DRAM_ENTRIES             64
#define IWL_CI_FSEQ_ENTRIES             8
#define IWL_PS_VERSION                  0
#define IWL_PS_CONTROL                  8
#define IWL_PS_PNVM                     16
#define IWL_PS_HWM                      32
#define IWL_PS_RBD                      48
#define IWL_PS_REDUCE_POWER             60
#define IWL_PS_STEP                     76
#define IWL_PS_FSEQ_OVERRIDE            84
#define IWL_PS_STEP_ANALOG              88
#define IWL_PS_DRAM                     124
#define IWL_PS_DRAM_UMAC                (IWL_PS_DRAM)
#define IWL_PS_DRAM_LMAC                (IWL_PS_DRAM + 8 * IWL_CI_DRAM_ENTRIES)
#define IWL_PS_DRAM_VIRTUAL             (IWL_PS_DRAM + 16 * IWL_CI_DRAM_ENTRIES)
#define IWL_PS_SIZE_COMMON              (IWL_PS_DRAM + 24 * IWL_CI_DRAM_ENTRIES)
#define IWL_PS_SIZE                     (IWL_PS_SIZE_COMMON + 8 * IWL_CI_FSEQ_ENTRIES)
#define IWL_PS_RB_SIZE_4K               IWL_BIT(16)
#define IWL_PS_MTR_MODE                 IWL_BIT(17)
#define IWL_PS_MTR_FORMAT_256B          0x000C0000

#define IWL_CI2_VERSION                 0
#define IWL_CI2_CONFIG                  4
#define IWL_CI2_PRPH_INFO               8
#define IWL_CI2_CR_HEAD                 16
#define IWL_CI2_TR_TAIL                 24
#define IWL_CI2_CR_TAIL                 32
#define IWL_CI2_MTR_BASE                52
#define IWL_CI2_MCR_BASE                60
#define IWL_CI2_MTR_SIZE                68
#define IWL_CI2_MCR_SIZE                70
#define IWL_CI2_PRPH_SCRATCH            88
#define IWL_CI2_PRPH_SCRATCH_SIZE       96
#define IWL_CI2_SIZE                    104
#define IWL_PNVM_DESC_SIZE              (8 * IWL_PNVM_MAX_CHUNKS)

/* The command header (fw/api/cmdhdr.h): the wide one of 8 bytes every command goes out with, cmd 0,
 * group 1, sequence 2, length 4, reserved 6, version 7. A legacy command (group 0) goes out with
 * group 1 in the header: the reference's transport rewrites a group-0 command id to DEF_ID before
 * building the header on a wide-header device (iwl-trans.c:322-325; IWL_ALWAYS_LONG_GROUP 1),
 * and the image declares the legacy commands under group 1 (TLV 48). The transmit command's
 * short header keeps group 0 (mvm/tx.c:567 sets only the id). */
#define IWL_CMD_HEADER_GROUP(g)         ((g) == IWL_GRP_LEGACY ? IWL_GRP_LONG : (g))

/* Transmit frame descriptors */
#define IWL_TFD_SIZE                    256
#define IWL_TFD_MAX_TBS                 25
#define IWL_TFD_TB_SIZE                 10
#define IWL_FIRST_TB_SIZE               20
#define IWL_BC_TABLE_ENTRIES            4096
#define IWL_BC_TABLE_SIZE               (IWL_BC_TABLE_ENTRIES * 2)

/* Receive descriptors */
#define IWL_RX_FREE_BD_SIZE             16
#define IWL_RX_USED_BD_SIZE             4
#define IWL_RX_CD_FRAGMENTED            0x01
#define IWL_RB_SIZE                     4096
#define IWL_RX_FRAME_SIZE_MASK          0x3FFF
#define IWL_RX_FRAME_INVALID            0x55550000
#define IWL_SEQ_RX_FRAME                0x8000
#define IWL_RX_QUEUE_WRPTR(q)           (((ULONG)(q) + 512) << 16)

/* Command groups and identifiers, verified against the reference enums: the groups are
 * fw/api/commands.h (LEGACY_GROUP 0x0, LONG_GROUP 0x1, SYSTEM_GROUP 0x2, MAC_CONF_GROUP 0x3,
 * DATA_PATH_GROUP 0x5, REGULATORY_AND_NVM_GROUP 0xc); the legacy ids are its iwl_legacy_cmds
 * (UCODE_ALIVE_NTFY 0x1, INIT_COMPLETE_NOTIF 0x4, PHY_CONTEXT_CMD 0x8, SCAN_COMPLETE_UMAC 0xf,
 * TX_CMD 0x1c, PHY_CONFIGURATION_CMD 0x6a, POWER_TABLE_CMD 0x77, TX_ANT_CONFIGURATION_CMD 0x98,
 * BT_CONFIG 0x9b, SCAN_ITERATION_COMPLETE_UMAC 0xb5, MCC_UPDATE_CMD 0xc8); the LONG group's
 * SCAN_CFG_CMD 0xc and the MAC_CONF group's SCAN_REQ_UMAC 0xd; the SYSTEM group's
 * SOC_CONFIGURATION_CMD 0x1 and INIT_EXTENDED_CFG_CMD 0x3; the MAC_CONF group of
 * fw/api/mac-cfg.h (SESSION_PROTECTION_CMD 0x5, MAC_CONFIG_CMD 0x8, LINK_CONFIG_CMD 0x9,
 * STA_CONFIG_CMD 0xA, MISSED_BEACONS_NOTIF 0xF6, SESSION_PROTECTION_NOTIF 0xFB); the DATA_PATH
 * group's SCD_QUEUE_CONFIG_CMD 0x17 (fw/api/datapath.h); PNVM_INIT_COMPLETE_NTFY 0xFE of
 * fw/api/nvm-reg.h. IWL_CMD_RX_MPDU 0xC1 was not checked in this pass. IWL_CMD_STA_REMOVE 0x0C is
 * struct iwl_remove_sta_cmd, the station id alone in 4 bytes (mvm/mld-sta.c:76-94
 * iwl_mvm_mld_rm_sta_from_fw, 0 flags: no reply waited for), which the image declares no version for
 * (firmware-gl-c0-fm-c0-c109-cmd-versions.txt). IWL_CMD_TXPATH_FLUSH 0x1E is a legacy command
 * (fw/api/commands.h:56, :156): struct iwl_tx_path_flush_cmd and its response of fw/api/tx.h:902-934
 * at the offsets of iwlflush.h; the image declares the command at 2 and its response at 1 */
#define IWL_GRP_LEGACY                  0x0
#define IWL_GRP_LONG                    0x1
#define IWL_GRP_SYSTEM                  0x2
#define IWL_GRP_MAC_CONF                0x3
#define IWL_GRP_DATA_PATH               0x5
#define IWL_GRP_REGULATORY              0xC

#define IWL_CMD_ALIVE                   0x01
#define IWL_CMD_INIT_COMPLETE           0x04
#define IWL_CMD_PHY_CONTEXT             0x08
#define IWL_CMD_SCAN_COMPLETE_UMAC      0x0F
#define IWL_CMD_TX                      0x1C
#define IWL_CMD_PHY_CONFIGURATION       0x6A
#define IWL_CMD_POWER_TABLE             0x77
#define IWL_CMD_TX_ANT_CONFIGURATION    0x98
#define IWL_CMD_BT_CONFIG               0x9B
#define IWL_CMD_SCAN_ITERATION_COMPLETE 0xB5
#define IWL_CMD_RX_MPDU                 0xC1
#define IWL_CMD_MCC_UPDATE              0xC8
#define IWL_CMD_SCAN_CFG                0x0C
#define IWL_CMD_SCAN_REQ_UMAC           0x0D
#define IWL_CMD_SOC_CONFIGURATION       0x01
#define IWL_CMD_INIT_EXTENDED_CFG       0x03
#define IWL_CMD_SESSION_PROTECTION      0x05
#define IWL_CMD_MAC_CONFIG              0x08
#define IWL_CMD_LINK_CONFIG             0x09
#define IWL_CMD_STA_CONFIG              0x0A
#define IWL_CMD_STA_REMOVE              0x0C
#define IWL_CMD_MISSED_BEACONS          0xF6
#define IWL_CMD_SESSION_PROTECTION_NOTIF 0xFB
#define IWL_CMD_SCD_QUEUE_CONFIG        0x17
#define IWL_CMD_TXPATH_FLUSH            0x1E
#define IWL_CMD_PNVM_INIT_COMPLETE      0xFE

#define IWL_CMD_HEADER_WIDE             8
#define IWL_TX_CMD_HEADER               4
#define IWL_CMD_QUEUE                   0
#define IWL_CMD_QUEUE_SIZE              128
#define IWL_CMD_SEQ(q, i)               ((USHORT)((((q) & 0x1F) << 8) | ((i) & 0xFF)))

/* ALIVE: the status value is IWL_ALIVE_STATUS_OK of fw/api/alive.h; the response is struct
 * iwl_alive_ntf of that header, UCODE_ALIVE_NTFY_API_S_VER_8 (the notification version the image
 * declares, TLV 48): status 0, flags 2, lmac_data[2] 4 (struct iwl_lmac_alive is 48 bytes: its
 * eight debug addresses), umac_data 100, sku_id 116 (struct iwl_sku_id: three words), imr 128,
 * platform_id 144: 152 bytes in all. Versions 6 and 7 put sku_id at the same place; earlier
 * ones carry none (mvm/fw.c iwl_alive_fn reads it from version 6 on). The command structure
 * offsets further down (PHY_CONFIGURATION, MAC_CONFIG, LINK_CONFIG, PHY_CONTEXT, STA_CONFIG,
 * SESSION_PROTECTION, SCD_QUEUE_CONFIG, the TX command, the RX MPDU and SCAN_REQ_UMAC) are
 * verified against the reference structs of the versions the image declares (host test t_cmds.c). */
#define IWL_ALIVE_STATUS_OK             0xCAFE
#define IWL_ALIVE_SIZE                  152
#define IWL_ALIVE_SKU_ID                116
/* The error-table addresses the firmware reports in ALIVE: iwl_lmac_debug_addrs.error_event_table_ptr
 * (fw/api/alive.h:42) at 16 in each struct iwl_lmac_alive (alive.h:52-60, 48 bytes), so at 20 and
 * 68 of the notification, and iwl_umac_debug_addrs.error_info_addr (alive.h:64) at 8 in struct
 * iwl_umac_alive (alive.h:68-72), so at 108.  The reference masks FW_ADDR_CACHE_CONTROL off
 * (fw/img.h:127, mvm/fw.c:205-214) and stores them at ALIVE.  The tables' layouts (fw/error-dump.h,
 * read by fw/dbg.c) are not in the pinned reference: the words are logged raw. */
#define IWL_FW_ADDR_CACHE_CONTROL       0xC0000000
#define IWL_ALIVE_LMAC1_ERR_TABLE       20
#define IWL_ALIVE_LMAC2_ERR_TABLE       68
#define IWL_ALIVE_UMAC_ERR_TABLE        108
#define IWL_ERR_TABLE_WORDS             16
/* The firmware file's own record of its error tables: TLV IWL_UCODE_TLV_TYPE_REGIONS (DEBUG_BASE + 3,
 * fw/file.h:37,120) carries one struct iwl_fw_ini_region_tlv per TLV (fw/api/dbg-tlv.h:180-196)
 * after the file TLV's 8-byte header: the ini header's version and domain (dbg-tlv.h:39-43), id 8,
 * type 12, sub_type 13, name 16 (IWL_FW_INI_MAX_NAME 32, dbg-tlv.h:11,187), and for a special device
 * memory region (type IWL_FW_INI_REGION_SPECIAL_DEVICE_MEMORY 17, dbg-tlv.h:402-420) the struct
 * iwl_fw_ini_region_special_device_memory at 48 (dbg-tlv.h:121-127: type, version, base_addr 52,
 * size 56, offset 60).  The reference reads the address as base_addr + offset without the
 * cache-control bits and keeps the UMAC, LMAC 1 and 2, TCM 1 and 2, RCM 1 and 2 tables by sub_type
 * (iwl-drv.c iwl_parse_dbg_tlv_assert_tables:732-786; the sub_types of dbg-tlv.h:430-436).  The
 * shipped image declares all seven; the ALIVE notification carries the UMAC and LMAC addresses
 * only (IWL_ALIVE_*_ERR_TABLE above), and the two agree */
#define IWL_TLV_TYPE_REGIONS            0x1000008
#define IWL_REGION_TYPE                 12
#define IWL_REGION_SUB_TYPE             13
#define IWL_REGION_SPECIAL_MEM          48
#define IWL_REGION_SPECIAL_BASE         52
#define IWL_REGION_SPECIAL_OFFSET       60
#define IWL_REGION_SPECIAL_MEM_END      64
#define IWL_REGION_SPECIAL_DEVICE_MEMORY 17
#define IWL_REGION_SUB_UMAC_ERROR_TABLE  5
#define IWL_REGION_SUB_LMAC1_ERROR_TABLE 7
#define IWL_REGION_SUB_LMAC2_ERROR_TABLE 10
#define IWL_REGION_SUB_TCM1_ERROR_TABLE  14
#define IWL_REGION_SUB_TCM2_ERROR_TABLE  16
#define IWL_REGION_SUB_RCM1_ERROR_TABLE  18
#define IWL_REGION_SUB_RCM2_ERROR_TABLE  20
/* The TCM and RCM error tables as the reference reads them, raw (fw/dump.c:208-220 struct
 * iwl_tcm_error_event_table, :253-271 struct iwl_rcm_error_event_table, both 23 words: valid,
 * error_id, blink2, ilink1, ilink2, data1-3, logpc, frame_pointer, stack_pointer, msgid, isr, then
 * TCM hw_status[5] sw_status[1] reserved[4], RCM frame_hw_status mbx_lmac_to_rcm_req
 * mbx_rcm_to_lmac_req mh_ctl mh_addr1_lo mh_info mh_err reserved[3]); the image's size 0x5c */
#define IWL_ERR_TABLE_TCM_WORDS         23

#define IWL_FW_CTXT_ACTION_ADD          1
#define IWL_FW_CTXT_ACTION_MODIFY       2
#define IWL_FW_CTXT_ACTION_REMOVE       3
#define IWL_FW_CTXT_INVALID             0xFFFFFFFF

/* INIT_EXTENDED_CFG: struct iwl_init_extended_cfg_cmd of fw/api/alive.h, one word of
 * enum iwl_extended_cfg_flags (DEBUG_CFG 0, NVM 1, PHY 2) naming the commands the firmware waits
 * for before it finishes init; the reference sends BIT(NVM) and adds BIT(PHY) only for a device
 * with tx antenna diversity (mvm/fw.c iwl_run_unified_mvm_ucode). NVM_ACCESS_COMPLETE follows it:
 * NVM_ACCESS_COMPLETE of fw/api/nvm-reg.h (REGULATORY_AND_NVM_GROUP 0x0, declared version 1),
 * struct iwl_nvm_access_complete_cmd, one reserved word */
#define IWL_INIT_NVM                    IWL_BIT(1)
#define IWL_INIT_PHY                    IWL_BIT(2)
#define IWL_CMD_NVM_ACCESS_COMPLETE     0x00
#define IWL_NVM_ACCESS_COMPLETE_SIZE    4

/* PHY_CONFIGURATION, 28 bytes */
#define IWL_PHY_CFG_CMD_SIZE            28

/* SOC_CONFIGURATION */
#define IWL_SOC_CONFIG_DISCRETE         IWL_BIT(0)
#define IWL_SOC_CONFIG_LOW_LATENCY      IWL_BIT(1)
#define IWL_SOC_LATENCY_US              12000

/* BT_CONFIG */
#define IWL_BT_COEX_NW                  1
#define IWL_BT_COEX_MODULES             (IWL_BIT(0) | IWL_BIT(4))

/* MCC_UPDATE: the request is struct iwl_mcc_update_cmd of fw/api/nvm-reg.h, 28 bytes (the reference
 * sends it whole whatever the declared command version: mvm/nvm.c iwl_mvm_update_mcc); the response
 * header is by notification version (LAR_UPDATE_MCC_CMD_RESP_S_VER_3 at :351, _VER_4 at :379,
 * _VER_8 at :409; the image declares 10): n_channels is the last word of the header and the
 * channel list follows it */
#define IWL_MCC_CMD_SIZE                28
#define IWL_MCC_RESP_HEADER_V3          16
#define IWL_MCC_RESP_HEADER_V4          20
#define IWL_MCC_RESP_HEADER_V8          24
/* IWL_UCODE_TLV_CAPA_MCC_UPDATE_11AX_SUPPORT of fw/file.h:527, capability number 89 of the
 * ENABLED_CAPABILITIES TLV (word 89 / 32, bit 89 % 32), which selects the 20-byte header */
#define IWL_FW_CAPA_MCC_11AX            89
#define IWL_NVM_CHANNEL_VALID           IWL_BIT(0)
#define IWL_NVM_CHANNEL_ACTIVE          IWL_BIT(3)
#define IWL_NVM_CHANNEL_RADAR           IWL_BIT(4)

/* MAC_CONFIG, 56 bytes */
#define IWL_MAC_CMD_SIZE                56
#define IWL_MAC_ID_AND_COLOR            0
#define IWL_MAC_ACTION                  4
#define IWL_MAC_TYPE                    8
#define IWL_MAC_ADDRESS                 12
#define IWL_MAC_FILTER_FLAGS            20
#define IWL_MAC_NIC_NOT_ACK             32
#define IWL_MAC_CLIENT_IS_ASSOC         36
#define IWL_MAC_CLIENT_ASSOC_ID         40
#define IWL_MAC_TYPE_BSS_STA            5
#define IWL_MAC_FILTER_ACCEPT_GRP       IWL_BIT(2)
#define IWL_MAC_FILTER_IN_BEACON        IWL_BIT(3)

/* LINK_CONFIG, 208 bytes: struct iwl_link_config_cmd of fw/api/mac-cfg.h:690-757 at _VER_9 (the
 * image declares 9): action 0, link_id 4, mac_id 8, phy_id 12, local_link_addr 16,
 * reserved_for_local_link_addr 22, modify_mask 24, active 28, the union of listen_lmac (_VER_1)
 * and block_tx (_VER_5), modify_bandwidth (_VER_6), reserved1[2] at 32, cck_rates 36, ofdm_rates 40,
 * cck_short_preamble 44, short_slot 48, protection_flags 52, qos_flags 56, ac[AC_NUM + 1] 60 (eight
 * bytes each, fw/api/mac.h:284-290 struct iwl_ac_qos: cw_min, cw_max, aifsn, fifos_mask, edca_txop;
 * the firmware's order AC_BK, AC_BE, AC_VI, AC_VO, fw/api/mac.h:23-28), htc_trig_based_pkt_ext 100,
 * rand_alloc_ecwmin 101, rand_alloc_ecwmax 102, ndp_fdbk_buff_th_exp 103, trig_based_txf[AC_NUM]
 * 104 (eight bytes each, fw/api/mac.h:409-414 struct iwl_he_backoff_conf), bi 136, dtim_interval
 * 140, puncture_mask 144 (_VER_3 removed), frame_time_rts_th 146 (_VER_9 removed), flags 148
 * (enum iwl_link_ctx_flags: BSS_COLOR_DIS BIT(0), MU_EDCA_CW BIT(1), mac-cfg.h:564-573), the union of
 * flags_mask (_VER_6 removed) and reserved4[3] + max_bssid_indicator (_VER_9) 152, ref_bssid_addr
 * 156, reserved 162, bssid_index 164, bss_color 165, spec_link_id 166, ul_mu_data_disable 167,
 * ibss_bssid_addr 168, reserved 174, npca_params 176 (_VER_7), prio_edca_params 184 (_VER_7),
 * reserved3[4] 192.  The builder is iwllink.h */
#define IWL_LINK_CMD_SIZE               208
#define IWL_LINK_ACTION                 0
#define IWL_LINK_ID                     4
#define IWL_LINK_MAC_ID                 8
#define IWL_LINK_PHY_ID                 12
#define IWL_LINK_ADDRESS                16
#define IWL_LINK_MODIFY_MASK            24
#define IWL_LINK_ACTIVE                 28
#define IWL_LINK_CCK_RATES              36
#define IWL_LINK_OFDM_RATES             40
#define IWL_LINK_SHORT_PREAMBLE         44
#define IWL_LINK_SHORT_SLOT             48
#define IWL_LINK_PROTECTION             52
#define IWL_LINK_QOS_FLAGS              56
#define IWL_LINK_AC                     60
#define IWL_LINK_AC_SIZE                8
#define IWL_LINK_BI                     136
#define IWL_LINK_DTIM                   140
#define IWL_LINK_FLAGS                  148
#define IWL_LINK_SPEC_ID                166
#define IWL_LINK_MODIFY_ACTIVE          IWL_BIT(0)
#define IWL_LINK_MODIFY_RATES           IWL_BIT(1)
#define IWL_LINK_MODIFY_PROTECT         IWL_BIT(2)
#define IWL_LINK_MODIFY_QOS             IWL_BIT(3)
#define IWL_LINK_MODIFY_BEACON          IWL_BIT(4)
#define IWL_LINK_MODIFY_BSS_COLOR_DIS   IWL_BIT(6)   /* fw/api/mac-cfg.h:523 LINK_CONTEXT_MODIFY_BSS_COLOR_DISABLE:
                                                      * in LINK_CONTEXT_MODIFY_ALL, which the reference sends
                                                      * after the association without the active flag (mvm/mac80211.c:3845) */

/* PHY_CONTEXT, 32 bytes: struct iwl_phy_context_cmd of fw/api/phy-ctxt.h:141-171, the layout of
 * _VER_3 to _VER_7 (the image declares 6): id_and_color 0, action 4, ci 8 (struct
 * iwl_fw_channel_info: channel as a word 8, band 12, width 13, ctrl_pos 14, reserved 15), lmac_id 16,
 * the union of rxchain_info (_VER_4 reserved) and sbb_bandwidth, sbb_ctrl_channel_loc,
 * puncture_mask (_VER_5 and _VER_6) at 20, dsp_cfg_flags 24, secondary_ctrl_chnl_loc 28,
 * reserved 29.  The reference's builder fills id_and_color, action, lmac_id and ci (mvm/phy-ctxt.c:69-75
 * and :137-153 iwl_mvm_phy_ctxt_cmd_data), and rxchain_info in the same word only for the command
 * versions 3 and 4 it sends (:211-241); for version 6 that word is the sbb union with sbb_bandwidth 0,
 * disabled (fw/api/phy-ctxt.h:148-150), which the zeroed command carries.  lmac_id is the 2.4 GHz
 * index for a firmware without CDB support (mvm/binding.c:170-176), a capability the image does not
 * declare: 0 */
#define IWL_PHY_CMD_SIZE                32
#define IWL_PHY_ID_AND_COLOR            0
#define IWL_PHY_ACTION                  4
#define IWL_PHY_CHANNEL                 8
#define IWL_PHY_BAND                    12
#define IWL_PHY_WIDTH                   13
#define IWL_PHY_CTRL_POS                14
#define IWL_PHY_SECONDARY_CTRL          28
#define IWL_PHY_CTRL_POS_ABOVE          0x4
#define IWL_PHY_BAND_5                  0
#define IWL_PHY_BAND_24                 1

/* STA_CONFIG, 112 bytes */
#define IWL_STA_CMD_SIZE                112
#define IWL_STA_ID                      0
#define IWL_STA_LINK_MASK               4
#define IWL_STA_PEER_MLD                8
#define IWL_STA_PEER_LINK               16
#define IWL_STA_TYPE                    24
#define IWL_STA_ASSOC_ID                28
#define IWL_STA_MFP                     36
#define IWL_STA_TYPE_PEER               0

/* SESSION_PROTECTION, 24 bytes */
#define IWL_SESSION_CMD_SIZE            24
#define IWL_SESSION_CONF_ASSOC          0

/* SCD_QUEUE_CONFIG, 36 bytes */
#define IWL_SCD_CMD_SIZE                36
#define IWL_SCD_ADD                     0
#define IWL_SCD_REMOVE                  1
#define IWL_SCD_RESP_SIZE               8
#define IWL_MGMT_TID                    15

/* TXPATH_FLUSH, 8 bytes: struct iwl_tx_path_flush_cmd (fw/api/tx.h:902-906, TX_PATH_FLUSH_CMD_API_S_VER_2,
 * the version the image declares): sta_id 0, tid_mask 4, reserved 6. The response
 * (TX_PATH_FLUSH_CMD_RSP_API_S_VER_1, :930-934): sta_id 0, num_flushed_queues 2, then
 * IWL_TX_FLUSH_QUEUE_RSP 16 entries (:908) of struct iwl_flush_queue_info (:917-922: tid 0,
 * queue_num 2, read_before_flush 4, read_after_flush 6, 8 bytes each): 4 + 16 * 8 = 132 bytes, and
 * the reference takes no other length for it (mvm/tx.c:2266-2269). The builders and readers are in
 * iwlflush.h */
#define IWL_FLUSH_CMD_SIZE              8
#define IWL_FLUSH_QUEUE_RSP             16
#define IWL_FLUSH_Q_SIZE                8
#define IWL_FLUSH_RSP_STA_ID            0
#define IWL_FLUSH_RSP_COUNT             2
#define IWL_FLUSH_RSP_QUEUES            4
#define IWL_FLUSH_RSP_SIZE              (IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_QUEUE_RSP * IWL_FLUSH_Q_SIZE)
#define IWL_FLUSH_Q_TID                 0
#define IWL_FLUSH_Q_QUEUE               2
#define IWL_FLUSH_Q_BEFORE              4
#define IWL_FLUSH_Q_AFTER               6

/* TX command, 28 bytes after the 4-byte header */
#define IWL_TX_CMD_SIZE                 28
#define IWL_TX_FLAGS_CMD_RATE           IWL_BIT(0)
#define IWL_TX_FLAGS_ENCRYPT_DIS        IWL_BIT(1)
#define IWL_TX_FLAGS_HIGH_PRI           IWL_BIT(2)
#define IWL_TX_OFFLOAD_MH_SHIFT         8
#define IWL_TX_OFFLOAD_PAD              IWL_BIT(13)
#define IWL_RATE_MOD_CCK                (0UL << 8)
#define IWL_RATE_MOD_OFDM               (1UL << 8)
#define IWL_RATE_ANT_A                  IWL_BIT(14)
#define IWL_TX_RESP_FRAME_COUNT         0
#define IWL_TX_RESP_QUEUE               36
#define IWL_TX_RESP_STATUS              40
#define IWL_TX_STATUS_SUCCESS           1
#define IWL_TX_STATUS_MASK              0xFF

/* RX MPDU descriptor, the v3 layout (fw/api/rx.h:544-643, REPLY_RX_MPDU_CMD notification versions
 * 3 and 5 to 10; the image declares 10): the common part of struct iwl_rx_mpdu_desc (:645-700,
 * IWL_RX_DESC_SIZE_V1 20) then v3: mpdu_len 0, mac_flags1 2, mac_flags2 3, amsdu_info 4, phy_info 5,
 * mac_phy_band 7 (the band in bits 6-7), raw_csum 8, status 12, reorder_data 16, filter_match 20,
 * rss_hash 24, partial_hash 28, raw_xsum 32, mac_context 35, rate_n_flags 36, energy_a 40,
 * energy_b 41, channel 42, ru 43, gp2_on_air_rise 44, tsf_on_air_rise 48, phy_data5 56, reserved 60:
 * 64 bytes.  The v1 layout of version 4 (:461-541) has energy_a 32, energy_b 33, channel 34 and 44
 * bytes; the choice by the declared version is iwlrxmpdu.h IwlRxMpduLayout */
#define IWL_RX_MPDU_DESC_SIZE           64
#define IWL_RX_MPDU_LEN                 0
#define IWL_RX_MPDU_FLAGS1              2
#define IWL_RX_MPDU_FLAGS2              3
#define IWL_RX_MPDU_PHY_BAND            7
#define IWL_RX_MPDU_STATUS              12
#define IWL_RX_MPDU_ENERGY_A            40
#define IWL_RX_MPDU_ENERGY_B            41
#define IWL_RX_MPDU_CHANNEL             42
#define IWL_RX_MPDU_FLAGS2_PAD          0x20
#define IWL_RX_MPDU_STATUS_CRC_OK       IWL_BIT(0)
#define IWL_RX_MPDU_STATUS_OVERRUN_OK   IWL_BIT(1)

/* SCAN_REQ_UMAC version 18, 1948 bytes */
#define IWL_SCAN_CMD_SIZE               1948
#define IWL_SCAN_UID                    0
#define IWL_SCAN_OOC_PRIORITY           4
#define IWL_SCAN_GEN                    8
#define IWL_SCAN_GEN_FLAGS              (IWL_SCAN_GEN + 0)
#define IWL_SCAN_GEN_START_LINK         (IWL_SCAN_GEN + 3)
#define IWL_SCAN_GEN_ACTIVE_DWELL       (IWL_SCAN_GEN + 4)
#define IWL_SCAN_GEN_ADWELL_2G          (IWL_SCAN_GEN + 6)
#define IWL_SCAN_GEN_ADWELL_5G          (IWL_SCAN_GEN + 7)
#define IWL_SCAN_GEN_ADWELL_SOCIAL      (IWL_SCAN_GEN + 8)
#define IWL_SCAN_GEN_MAX_BUDGET         (IWL_SCAN_GEN + 10)
#define IWL_SCAN_GEN_PRIORITY           (IWL_SCAN_GEN + 28)
#define IWL_SCAN_GEN_PASSIVE_DWELL      (IWL_SCAN_GEN + 32)
#define IWL_SCAN_CHAN                   44
#define IWL_SCAN_CHAN_FLAGS             (IWL_SCAN_CHAN + 0)
#define IWL_SCAN_CHAN_COUNT             (IWL_SCAN_CHAN + 1)
#define IWL_SCAN_CHAN_N_APS             (IWL_SCAN_CHAN + 2)
#define IWL_SCAN_CHAN_CFG               (IWL_SCAN_CHAN + 4)
#define IWL_SCAN_CHAN_CFG_SIZE          8
#define IWL_SCAN_MAX_CHANNELS           68
#define IWL_SCAN_PERIODIC               592
#define IWL_SCAN_PROBE                  604
#define IWL_SCAN_PREQ_MAC_HEADER        (IWL_SCAN_PROBE + 0)
#define IWL_SCAN_PREQ_BAND_DATA         (IWL_SCAN_PROBE + 4)
#define IWL_SCAN_PREQ_COMMON            (IWL_SCAN_PROBE + 16)
#define IWL_SCAN_PREQ_BUF               (IWL_SCAN_PROBE + 20)
#define IWL_SCAN_PREQ_BUF_SIZE          512
#define IWL_SCAN_DIRECT                 (IWL_SCAN_PROBE + 536)
#define IWL_SCAN_DIRECT_SIZE            34
#define IWL_SCAN_GEN_FLAGS_PASS_ALL     IWL_BIT(1)
#define IWL_SCAN_GEN_FLAGS_ALL_RX       IWL_BIT(6)
#define IWL_SCAN_GEN_FLAGS_ADWELL       IWL_BIT(7)
#define IWL_SCAN_GEN_FLAGS_PASSIVE      IWL_BIT(11)
#define IWL_SCAN_CHAN_FLAG_ORDER        IWL_BIT(5)
#define IWL_SCAN_CHAN_BAND_SHIFT        30
#define IWL_SCAN_PRIORITY_EXT_6         6
#define IWL_SCAN_DWELL_ACTIVE           10
#define IWL_SCAN_DWELL_PASSIVE          110
#define IWL_SCAN_COMPLETE_STATUS        6
#define IWL_SCAN_CONFIG_SIZE            12

/* SEC_KEY and power */
#define IWL_POWER_CMD_SIZE              4
