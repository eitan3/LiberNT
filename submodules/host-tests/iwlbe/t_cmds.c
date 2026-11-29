/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The iwlbe firmware command and notification offsets against the layouts of the
 *              reference headers at the command and notification versions the shipped image
 *              declares (its TLV 48: firmware-gl-c0-fm-c0-c109), byte for byte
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
#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwlhw.h"

/* The command headers of fw/api/cmdhdr.h: the wide one every command goes out with (8 bytes:
 * cmd, group, sequence, length, reserved, version), the short one of the transmit command */
C_ASSERT(IWL_CMD_HEADER_WIDE == 8);
C_ASSERT(IWL_TX_CMD_HEADER == 4);
C_ASSERT(IWL_FW_CMD_VER_UNKNOWN == 99 && IWL_FW_CMD_VERSION_ENTRY_SIZE == 4);
/* the wide header's group byte: a legacy command goes out under group 1 (iwl-trans.c:322-325,
 * DEF_ID), every other group as it is */
C_ASSERT(IWL_CMD_HEADER_GROUP(IWL_GRP_LEGACY) == 1 && IWL_CMD_HEADER_GROUP(IWL_GRP_LONG) == 1);
C_ASSERT(IWL_CMD_HEADER_GROUP(IWL_GRP_SYSTEM) == 2 && IWL_CMD_HEADER_GROUP(IWL_GRP_MAC_CONF) == 3);
C_ASSERT(IWL_CMD_HEADER_GROUP(IWL_GRP_DATA_PATH) == 5 && IWL_CMD_HEADER_GROUP(IWL_GRP_REGULATORY) == 12);

/* ALIVE, UCODE_ALIVE_NTFY_API_S_VER_8 (fw/api/alive.h): struct iwl_alive_ntf is 152 bytes; the SKU
 * id the PNVM lookup needs follows the two 48-byte LMAC blocks and the 16-byte UMAC block */
C_ASSERT(IWL_ALIVE_SIZE == 152);
C_ASSERT(IWL_ALIVE_STATUS_OK == 0xCAFE);
C_ASSERT(IWL_ALIVE_SKU_ID == 4 + 2 * 48 + 16);
/* the error-table addresses the driver records at ALIVE (iwlhw.h): error_event_table_ptr at 16 in
 * each struct iwl_lmac_alive (alive.h:42, :52-60), error_info_addr at 8 in struct iwl_umac_alive
 * (alive.h:64, :68-72), masked of FW_ADDR_CACHE_CONTROL (fw/img.h:127) */
C_ASSERT(IWL_ALIVE_LMAC1_ERR_TABLE == 4 + 16);
C_ASSERT(IWL_ALIVE_LMAC2_ERR_TABLE == 4 + 48 + 16);
C_ASSERT(IWL_ALIVE_UMAC_ERR_TABLE == 4 + 2 * 48 + 8);
C_ASSERT(IWL_FW_ADDR_CACHE_CONTROL == 0xC0000000);

/* The commands the driver sends, at the command versions the image declares (its TLV 48), against
 * the reference structs of exactly those versions: sizes and the offsets the driver writes. */
/* INIT_EXTENDED_CFG (not declared by the image): enum iwl_extended_cfg_flags of fw/api/alive.h,
 * NVM 1 and PHY 2 as bits; the reference's value for a device without tx antenna diversity is
 * BIT(NVM) alone (mvm/fw.c iwl_run_unified_mvm_ucode). NVM_ACCESS_COMPLETE 1 (declared):
 * REGULATORY_AND_NVM_GROUP 0x0, struct iwl_nvm_access_complete_cmd of fw/api/nvm-reg.h, 4 bytes */
C_ASSERT(IWL_INIT_NVM == 0x02 && IWL_INIT_PHY == 0x04);
C_ASSERT(IWL_CMD_NVM_ACCESS_COMPLETE == 0x00 && IWL_NVM_ACCESS_COMPLETE_SIZE == 4);
/* PHY_CONFIGURATION 3: struct iwl_phy_cfg_cmd_v3 (fw/api/config.h) is 28 bytes: phy_cfg 0,
 * calib_control 4 (flow_trigger 4, event_trigger 8), phy_specific_cfg 12 (four words) */
C_ASSERT(IWL_PHY_CFG_CMD_SIZE == 28);
/* POWER_TABLE 7: struct iwl_device_power_cmd (fw/api/power.h): flags 0 (two bytes), reserved 2 */
C_ASSERT(IWL_POWER_CMD_SIZE == 4);
/* MCC_UPDATE 1: struct iwl_mcc_update_cmd (fw/api/nvm-reg.h) is 28 bytes; the response header
 * by notification version: v3 16, v4 20, v8 24, n_channels the last word before the list */
C_ASSERT(IWL_MCC_CMD_SIZE == 28 && IWL_MCC_RESP_HEADER_V3 == 16 && IWL_MCC_RESP_HEADER_V4 == 20 && IWL_MCC_RESP_HEADER_V8 == 24);
/* SCAN_CFG 5: struct iwl_scan_config (fw/api/scan.h): cam 0, promiscuous 1, bcast_sta_id 2,
 * reserved 3, tx_chains 4, rx_chains 8: 12 bytes */
C_ASSERT(IWL_SCAN_CONFIG_SIZE == 12);
/* MAC_CONFIG 4: struct iwl_mac_config_cmd (fw/api/mac-cfg.h): id_and_color 0, action 4, mac_type 8,
 * local_mld_addr 12, filter_flags 20, wifi_gen 24, nic_not_ack_enabled 32, client 36
 * (is_assoc 36, assoc_id 40): 56 bytes */
C_ASSERT(IWL_MAC_CMD_SIZE == 56 && IWL_MAC_ID_AND_COLOR == 0 && IWL_MAC_ACTION == 4 && IWL_MAC_TYPE == 8);
C_ASSERT(IWL_MAC_ADDRESS == 12 && IWL_MAC_FILTER_FLAGS == 20 && IWL_MAC_NIC_NOT_ACK == 32);
C_ASSERT(IWL_MAC_CLIENT_IS_ASSOC == 36 && IWL_MAC_CLIENT_ASSOC_ID == 40);
C_ASSERT(IWL_MAC_TYPE_BSS_STA == 5 && IWL_MAC_FILTER_ACCEPT_GRP == 0x04 && IWL_MAC_FILTER_IN_BEACON == 0x08);
/* LINK_CONFIG 9: the reference sends struct iwl_link_config_cmd whole (mvm/link.c:16), 208 bytes:
 * action 0, link_id 4, mac_id 8, phy_id 12, local_link_addr 16, modify_mask 24, active 28,
 * cck_rates 36, ofdm_rates 40, short_preamble 44, short_slot 48, protection_flags 52, qos_flags 56,
 * ac[5] 60 (eight bytes each), trig_based_txf[4] 104 (eight bytes each), bi 136, dtim_interval 140,
 * flags 148, spec_link_id 166 */
C_ASSERT(IWL_LINK_CMD_SIZE == 208 && IWL_LINK_ACTION == 0 && IWL_LINK_ID == 4 && IWL_LINK_MAC_ID == 8 && IWL_LINK_PHY_ID == 12);
C_ASSERT(IWL_LINK_ADDRESS == 16 && IWL_LINK_MODIFY_MASK == 24 && IWL_LINK_ACTIVE == 28);
C_ASSERT(IWL_LINK_CCK_RATES == 36 && IWL_LINK_OFDM_RATES == 40 && IWL_LINK_SHORT_PREAMBLE == 44);
C_ASSERT(IWL_LINK_SHORT_SLOT == 48 && IWL_LINK_PROTECTION == 52 && IWL_LINK_QOS_FLAGS == 56);
C_ASSERT(IWL_LINK_AC == 60 && IWL_LINK_AC_SIZE == 8 && IWL_LINK_BI == 60 + 5 * 8 + 4 + 4 * 8 && IWL_LINK_BI == 136);
C_ASSERT(IWL_LINK_DTIM == 140 && IWL_LINK_FLAGS == 148 && IWL_LINK_SPEC_ID == 166);
C_ASSERT(IWL_LINK_MODIFY_ACTIVE == 0x01 && IWL_LINK_MODIFY_RATES == 0x02 && IWL_LINK_MODIFY_PROTECT == 0x04);
C_ASSERT(IWL_LINK_MODIFY_QOS == 0x08 && IWL_LINK_MODIFY_BEACON == 0x10);
/* STA_CONFIG 3: struct iwl_sta_cfg_cmd (fw/api/mac-cfg.h): sta_id 0, link_mask 4, peer_mld_address 8,
 * peer_link_address 16, station_type 24, assoc_id 28, mfp 36: 112 bytes; STATION_TYPE_PEER 0 */
C_ASSERT(IWL_STA_CMD_SIZE == 112 && IWL_STA_ID == 0 && IWL_STA_LINK_MASK == 4 && IWL_STA_PEER_MLD == 8);
C_ASSERT(IWL_STA_PEER_LINK == 16 && IWL_STA_TYPE == 24 && IWL_STA_ASSOC_ID == 28 && IWL_STA_MFP == 36 && IWL_STA_TYPE_PEER == 0);
/* SESSION_PROTECTION 2: struct iwl_session_prot_cmd (fw/api/time-event.h): id_and_color 0, action 4,
 * conf_id 8, duration_tu 12, repetition_count 16, interval 20: 24 bytes; the association
 * protection's conf_id is SESSION_PROTECT_CONF_ASSOC, 0 */
C_ASSERT(IWL_SESSION_CMD_SIZE == 24 && IWL_SESSION_CONF_ASSOC == 0);
/* PHY_CONTEXT 6: struct iwl_phy_context_cmd (fw/api/phy-ctxt.h): id_and_color 0, action 4, ci 8
 * (channel 8 as a word, band 12, width 13, ctrl_pos 14), lmac_id 16, sbb 20, dsp_cfg_flags 24,
 * secondary_ctrl_chnl_loc 28: 32 bytes */
C_ASSERT(IWL_PHY_CMD_SIZE == 32 && IWL_PHY_ID_AND_COLOR == 0 && IWL_PHY_ACTION == 4 && IWL_PHY_CHANNEL == 8);
C_ASSERT(IWL_PHY_BAND == 12 && IWL_PHY_WIDTH == 13 && IWL_PHY_CTRL_POS == 14 && IWL_PHY_SECONDARY_CTRL == 28);
C_ASSERT(IWL_PHY_CTRL_POS_ABOVE == 0x4 && IWL_PHY_BAND_5 == 0 && IWL_PHY_BAND_24 == 1);
/* SCD_QUEUE_CONFIG 3: struct iwl_scd_queue_cfg_cmd (fw/api/datapath.h): operation 0, u.add.sta_mask 4,
 * tid 8, flags 12, cb_size 16, bc_dram_addr 20, tfdq_dram_addr 28: 36 bytes */
C_ASSERT(IWL_SCD_CMD_SIZE == 36 && IWL_SCD_ADD == 0 && IWL_SCD_REMOVE == 1);
/* TX_CMD 12: struct iwl_tx_cmd (fw/api/tx.h) after the short header: len 0, flags 2, offload_assist 4,
 * dram_info 8, rate_n_flags 16, driver_timestamp 20, reserved 24: 28 bytes (enum iwl_tx_cmd_flags:
 * CMD_RATE BIT(0), ENCRYPT_DIS BIT(1); TX_CMD_OFFLD_MH_SIZE 8, TX_CMD_OFFLD_PAD 13); its response
 * (TX_RSP_API_S_VER_9): frame_count 0, tx_queue 36, status 40 (TX_STATUS_SUCCESS 0x01, mask 0xff) */
C_ASSERT(IWL_TX_CMD_SIZE == 28 && IWL_TX_FLAGS_CMD_RATE == 0x01 && IWL_TX_FLAGS_ENCRYPT_DIS == 0x02);
C_ASSERT(IWL_TX_OFFLOAD_MH_SHIFT == 8 && IWL_TX_OFFLOAD_PAD == 0x2000);
C_ASSERT(IWL_TX_RESP_FRAME_COUNT == 0 && IWL_TX_RESP_QUEUE == 36 && IWL_TX_RESP_STATUS == 40);
C_ASSERT(IWL_TX_STATUS_SUCCESS == 0x01 && IWL_TX_STATUS_MASK == 0xFF);
/* REPLY_RX_MPDU_CMD 10: struct iwl_rx_mpdu_desc (fw/api/rx.h, the same layout from version 3 to 10):
 * mpdu_len 0, mac_flags1 2, mac_flags2 3, mac_phy_band 7 (the band in bits 6-7), status 12, the v3
 * part 20 (energy_a 40, energy_b 41, channel 42): 64 bytes; MFLG2_PAD 0x20, CRC_OK BIT(0),
 * OVERRUN_OK BIT(1) */
C_ASSERT(IWL_RX_MPDU_DESC_SIZE == 64 && IWL_RX_MPDU_LEN == 0 && IWL_RX_MPDU_FLAGS1 == 2 && IWL_RX_MPDU_FLAGS2 == 3);
C_ASSERT(IWL_RX_MPDU_PHY_BAND == 7 && IWL_RX_MPDU_STATUS == 12 && IWL_RX_MPDU_ENERGY_A == 40 && IWL_RX_MPDU_ENERGY_B == 41 && IWL_RX_MPDU_CHANNEL == 42);
C_ASSERT(IWL_RX_MPDU_FLAGS2_PAD == 0x20 && IWL_RX_MPDU_STATUS_CRC_OK == 0x01 && IWL_RX_MPDU_STATUS_OVERRUN_OK == 0x02);
/* SCAN_REQ_UMAC 18: struct iwl_scan_req_umac_v18 (fw/api/scan.h): uid 0, ooc_priority 4,
 * general_params 8 (36 bytes), channel_params 44 (flags 44, count 45, n_aps_override 46, 68
 * channel configurations of eight bytes from 48), periodic_params 592 (12 bytes), probe_params 604
 * (mac_header 604, band_data 608, common_data 620, buf 624 (512), direct_scan 1140 (20 of 34)): 1948 */
C_ASSERT(IWL_SCAN_CMD_SIZE == 1948 && IWL_SCAN_UID == 0 && IWL_SCAN_OOC_PRIORITY == 4 && IWL_SCAN_GEN == 8 && IWL_SCAN_CHAN == 44);
C_ASSERT(IWL_SCAN_CHAN_CFG == 48 && IWL_SCAN_CHAN_CFG_SIZE == 8 && IWL_SCAN_MAX_CHANNELS == 68 && IWL_SCAN_CHAN_CFG + 68 * 8 == 592);
C_ASSERT(IWL_SCAN_PERIODIC == 592 && IWL_SCAN_PROBE == 604 && IWL_SCAN_PREQ_BAND_DATA == 608 && IWL_SCAN_PREQ_COMMON == 620);
C_ASSERT(IWL_SCAN_PREQ_BUF == 624 && IWL_SCAN_PREQ_BUF_SIZE == 512 && IWL_SCAN_DIRECT == 1140 && IWL_SCAN_DIRECT_SIZE == 34);
C_ASSERT(IWL_SCAN_GEN_FLAGS == 8 && IWL_SCAN_GEN_START_LINK == 11 && IWL_SCAN_GEN_ACTIVE_DWELL == 12 && IWL_SCAN_GEN_ADWELL_2G == 14);
C_ASSERT(IWL_SCAN_GEN_ADWELL_5G == 15 && IWL_SCAN_GEN_ADWELL_SOCIAL == 16 && IWL_SCAN_GEN_MAX_BUDGET == 18 && IWL_SCAN_GEN_PRIORITY == 36 && IWL_SCAN_GEN_PASSIVE_DWELL == 40);
C_ASSERT(IWL_SCAN_CHAN_FLAGS == 44 && IWL_SCAN_CHAN_COUNT == 45 && IWL_SCAN_CHAN_N_APS == 46 && IWL_SCAN_CHAN_BAND_SHIFT == 30);
/* SCAN_COMPLETE_UMAC 1: struct iwl_umac_scan_complete: status at 6 */
C_ASSERT(IWL_SCAN_COMPLETE_STATUS == 6);
/* the groups: fw/api/commands.h */
C_ASSERT(IWL_GRP_LONG == 1 && IWL_GRP_SYSTEM == 2 && IWL_GRP_MAC_CONF == 3 && IWL_GRP_DATA_PATH == 5 && IWL_GRP_REGULATORY == 12);

static void TestAliveSkuId(void)
{
    unsigned char Alive[IWL_ALIVE_SIZE];
    unsigned int i;

    /* a v8 notification with a SKU id: the three words sit at 116, nothing else does */
    memset(Alive, 0, sizeof(Alive));
    Alive[0] = 0xFE; Alive[1] = 0xCA;                         /* status 0xCAFE, little endian */
    for (i = 0; i < 12; i++) Alive[IWL_ALIVE_SKU_ID + i] = (unsigned char)(0x10 + i);
    assert(Alive[0] == 0xFE && Alive[1] == 0xCA);
    assert(memcmp(Alive + IWL_ALIVE_SKU_ID, "\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1b", 12) == 0);
    /* the words the driver reads: 0x13121110 0x17161514 0x1b1a1918 */
    assert(Alive[IWL_ALIVE_SKU_ID] == 0x10 && Alive[IWL_ALIVE_SKU_ID + 11] == 0x1b);
    /* the old offset 108 was the UMAC debug-pointer block, not the SKU id */
    assert(memcmp(Alive + 108, "\x00\x00\x00\x00\x00\x00\x00\x00\x10\x11\x12\x13", 12) == 0);
    printf("alive: 152 bytes, status 0xCAFE at 0, sku id at 116 (three words), the debug pointers at 108\n");
}

int main(void)
{
    TestAliveSkuId();
    printf("iwlbe cmds: the command and notification offsets pinned, 1 test passed\n");
    return 0;
}
