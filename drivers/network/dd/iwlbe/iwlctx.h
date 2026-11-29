/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The MAC_CONFIG_CMD, PHY_CONTEXT_CMD and SESSION_PROTECTION_CMD builders, free of NDIS so
 *              the host test can pin every field against the reference's commands at the versions the
 *              image declares
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwllink.h"

/*
 * Sources (LICENSING.md rule 7: interfaces and data formats dictated by function, re-declared
 * from the Linux iwlwifi files named per block, GPL-2.0 OR BSD-3-Clause, definitions only):
 *   fw/api/mac-cfg.h:454-473     struct iwl_mac_config_cmd, the version 4 the image declares, 56 bytes at
 *                              the offsets of iwlhw.h IWL_MAC_*: id_and_color, action, mac_type,
 *                              local_mld_addr, filter_flags (:339-344), wifi_gen, nic_not_ack_enabled and
 *                              the client data (:301-311) at 36: is_assoc, assoc_id at 40, data_policy,
 *                              ctwin; the nan data of the union ends the struct at 56
 *   mvm/mld-mac.c:97-148         iwl_mvm_mld_mac_ctxt_cmd_sta, the station's MAC context of the MLD API:
 *                              multicast frames always (MAC_CFG_FILTER_ACCEPT_GRP, :112), beacons while
 *                              not associated (:135), is_assoc 0 until the association (:130) then 1 with
 *                              assoc_id the AID (:121, :138); :25-83 the common part: id_and_color the
 *                              MAC's id (:40), the type (:43), the MLD address (:45), no HE for a link
 *                              without it (:47-48, :65-66); nic_not_ack_enabled the inverse of
 *                              iwl_mvm_is_nic_ack_enabled (:53-54), which reads the device's own HE
 *                              capability's ACK_EN bit (mvm/mac80211.c:2400-2413): the capability
 *                              iwl-nvm-parse.c:563-576 declares for a station carries 32BIT_BA_BITMAP
 *                              alone in mac_cap_info[2] and no later code adds ACK_EN to it (:898-904,
 *                              mac80211.c:3555-3556 touch other octets), so the bit is clear and the
 *                              field is 1
 *   fw/api/mac-cfg.h:32-34, 115-117   SESSION_PROTECTION_CMD 0x5 and its notification 0xFB of MAC_CONF_GROUP
 *   mvm/time-event.c:1415-1468   iwl_mvm_schedule_session_protection: id_and_color the link's fw id in the
 *                              MLD API (:722-730, "link ID == MAC ID" at :960), action ADD, conf_id
 *                              SESSION_PROTECT_CONF_ASSOC, duration_tu 900 TU (mvm/mac80211.c:2621-2622)
 *   mvm/time-event.c:740-761     iwl_mvm_cancel_session_protection ends it: id_and_color the link, action
 *                              FW_CTXT_ACTION_REMOVE, conf_id SESSION_PROTECT_CONF_ASSOC, the other words
 *                              zero as the designated initializer leaves them; reached from
 *                              iwl_mvm_stop_session_protection (:913-942) through
 *                              __iwl_mvm_remove_time_event (:798-836: with the SESSION_PROT_CMD
 *                              capability and a conf_id below SESSION_PROTECT_CONF_MAX_ID, "Session
 *                              protection is still ongoing. Cancel it"); the reference stops it when a
 *                              beacon of the associated AP arrives (mvm/mac80211.c:2673-2679), when the
 *                              station leaves the association (:4053, :4061), when a link is deactivated
 *                              (mvm/link.c:112-118) and when an authentication or an association fails
 *                              (mvm/mac80211.c:4155-4167), not when it succeeds
 *   fw/api/time-event.h:483-492 struct iwl_session_prot_cmd: id_and_color, action, conf_id, duration_tu,
 *                              repetition_count, interval, 24 bytes; :484-486 "The firmware supports only one
 *                              concurrent session protection per vif. Adding a new session protection will
 *                              remove any currently running session" (fw/api/session-protect.h is not in
 *                              the reference set)
 *   fw/api/phy-ctxt.h:152-175    struct iwl_phy_context_cmd, the layout of _VER_6 the image declares, 32
 *                              bytes at IWL_PHY_*: id_and_color, action, the channel info (:65-71: the
 *                              channel as a word, band, width, ctrl_pos, reserved), lmac_id, the sbb union
 *                              (:159-166), dsp_cfg_flags, secondary_ctrl_chnl_loc, reserved
 *   mvm/phy-ctxt.c:69-76, 137-153  the header and the data the reference fills at _VER_6: lmac_id 0 for a
 *                              firmware without CDB support (mvm/binding.c:170-176), the channel info
 *                              (mvm/mvm.h:2568-2600: the channel number, PHY_BAND_5 0 or PHY_BAND_24 1 of
 *                              phy-ctxt.h:11-12, IWL_PHY_CHANNEL_MODE20 0, ctrl_pos 0 at 20 MHz, :36-49);
 *                              the rx chains go to the RLC command from its version 2 (phy-ctxt.c:149-152;
 *                              the image declares 3), so the sbb union word stays zero
 */

/* What the driver knows of its MAC context when it builds the command */
typedef struct _IWL_MAC_PARAMS
{
    unsigned long Action;            /* IWL_FW_CTXT_ACTION_* */
    unsigned long IdAndColor;        /* the MAC context's id and color as the firmware numbers them */
    const unsigned char *Address;    /* the MLD address, six bytes; NULL leaves zeros */
    int Associated;                  /* is_assoc: the association state of the MAC */
    unsigned short Aid;              /* the AID the AP assigned; 0 before the association */
} IWL_MAC_PARAMS, *PIWL_MAC_PARAMS;

/* Build MAC_CONFIG_CMD (IWL_MAC_CMD_SIZE bytes) as the reference's station context: the identifiers and
 * the type for every action, the address, the filters of a station (multicast frames; beacons, which
 * the driver keeps on after the association as its link watchdog counts them), is_assoc and the AID,
 * nic_not_ack_enabled 1 as the reference sends it for this device.  The fields the reference leaves at
 * zero for a link without HE stay zero: the wifi generation support, the client's data_policy, ctwin
 * and the nan tail.  Size is the caller's buffer and must be at least IWL_MAC_CMD_SIZE. */
static inline
void
IwlMacConfigBuild(
    unsigned char *Cmd,
    unsigned long Size,
    const IWL_MAC_PARAMS *P)
{
    unsigned long i;

    for (i = 0; i < Size; i++)
        Cmd[i] = 0;
    if (Size < IWL_MAC_CMD_SIZE)
        return;

    IwlLinkPutLe32(Cmd + IWL_MAC_ID_AND_COLOR, P->IdAndColor);
    IwlLinkPutLe32(Cmd + IWL_MAC_ACTION, P->Action);
    IwlLinkPutLe32(Cmd + IWL_MAC_TYPE, IWL_MAC_TYPE_BSS_STA);
    if (P->Address)
        for (i = 0; i < IWL_LINK_ADDRESS_LENGTH; i++)
            Cmd[IWL_MAC_ADDRESS + i] = P->Address[i];
    IwlLinkPutLe32(Cmd + IWL_MAC_FILTER_FLAGS, IWL_MAC_FILTER_ACCEPT_GRP | IWL_MAC_FILTER_IN_BEACON);
    IwlLinkPutLe32(Cmd + IWL_MAC_NIC_NOT_ACK, 1);
    Cmd[IWL_MAC_CLIENT_IS_ASSOC] = P->Associated ? 1 : 0;
    IwlLinkPutLe16(Cmd + IWL_MAC_CLIENT_ASSOC_ID, P->Aid);
}

typedef struct _IWL_PHY_PARAMS
{
    unsigned long Action;            /* IWL_FW_CTXT_ACTION_* */
    unsigned long IdAndColor;        /* the PHY context's id and color as the firmware numbers them */
    unsigned long Channel;           /* the channel number; the band follows it */
} IWL_PHY_PARAMS, *PIWL_PHY_PARAMS;

/* Build PHY_CONTEXT_CMD (IWL_PHY_CMD_SIZE bytes) at the image's version 6 as the reference's builder
 * fills it for a 20 MHz channel: the identifiers and the action, the channel number, the band by the
 * channel (5 GHz above channel 14), width 20 MHz, the control position 0 (mvm/phy-ctxt.c:36-49); lmac_id,
 * the sbb union, dsp_cfg_flags and secondary_ctrl_chnl_loc stay zero.  Size is the caller's buffer and
 * must be at least IWL_PHY_CMD_SIZE. */
static inline
void
IwlPhyContextBuild(
    unsigned char *Cmd,
    unsigned long Size,
    const IWL_PHY_PARAMS *P)
{
    unsigned long i;

    for (i = 0; i < Size; i++)
        Cmd[i] = 0;
    if (Size < IWL_PHY_CMD_SIZE)
        return;

    IwlLinkPutLe32(Cmd + IWL_PHY_ID_AND_COLOR, P->IdAndColor);
    IwlLinkPutLe32(Cmd + IWL_PHY_ACTION, P->Action);
    IwlLinkPutLe32(Cmd + IWL_PHY_CHANNEL, P->Channel);
    Cmd[IWL_PHY_BAND] = P->Channel > 14 ? IWL_PHY_BAND_5 : IWL_PHY_BAND_24;
    Cmd[IWL_PHY_WIDTH] = 0;
    Cmd[IWL_PHY_CTRL_POS] = 0;
}

#define IWL_SESSION_CMD_WORDS          4            /* the four words the reference's command carries
                                                      * (mvm/time-event.c:1425-1430) */

/* Build SESSION_PROTECTION_CMD as the reference schedules it before an authentication (mvm/time-event.c:1425-1430):
 * the link's fw id as id_and_color, action ADD, SESSION_PROTECT_CONF_ASSOC, the duration in TU.  The rest
 * of the caller's buffer stays zero.  Size is the caller's buffer and must hold the four words. */
static inline
void
IwlSessionProtectBuild(
    unsigned char *Cmd,
    unsigned long Size,
    unsigned long LinkId,
    unsigned long DurationTu)
{
    unsigned long i;

    for (i = 0; i < Size; i++)
        Cmd[i] = 0;
    if (Size < IWL_SESSION_CMD_WORDS * 4)
        return;

    IwlLinkPutLe32(Cmd + 0, LinkId);
    IwlLinkPutLe32(Cmd + 4, IWL_FW_CTXT_ACTION_ADD);
    IwlLinkPutLe32(Cmd + 8, IWL_SESSION_CONF_ASSOC);
    IwlLinkPutLe32(Cmd + 12, DurationTu);
}

/* End the link's session protection as the reference's iwl_mvm_cancel_session_protection sends it
 * (mvm/time-event.c:740-761): the link's fw id as id_and_color, the REMOVE action and the association
 * protection as conf_id, the duration, the repetition count and the interval zero.  The rest of the
 * caller's buffer stays zero.  Size is the caller's buffer and must hold the six words. */
static inline
void
IwlSessionProtectEnd(
    unsigned char *Cmd,
    unsigned long Size,
    unsigned long LinkId)
{
    unsigned long i;

    for (i = 0; i < Size; i++)
        Cmd[i] = 0;
    if (Size < IWL_SESSION_CMD_SIZE)
        return;

    IwlLinkPutLe32(Cmd + 0, LinkId);
    IwlLinkPutLe32(Cmd + 4, IWL_FW_CTXT_ACTION_REMOVE);
    IwlLinkPutLe32(Cmd + 8, IWL_SESSION_CONF_ASSOC);
}
