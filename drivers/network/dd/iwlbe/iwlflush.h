/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The TXPATH_FLUSH command for a station and the response that lists the queues the
 *              firmware dumped, free of NDIS so the host test can pin the bytes against the
 *              reference's structures
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include "iwlhw.h"

/*
 * Sources (LICENSING.md rule 7: interfaces and data formats dictated by function, re-declared
 * from the Linux iwlwifi files named per block, GPL-2.0 OR BSD-3-Clause, definitions only):
 *   fw/api/commands.h:56, :156   TXPATH_FLUSH 0x1e, a legacy command: the header's group byte
 *                                 is the long group's (iwlhw.h IWL_CMD_HEADER_GROUP)
 *   fw/api/tx.h:902-906          struct iwl_tx_path_flush_cmd, TX_PATH_FLUSH_CMD_API_S_VER_2 (the
 *                                 image declares 2): sta_id, tid_mask, reserved
 *   fw/api/tx.h:908-934          IWL_TX_FLUSH_QUEUE_RSP 16, struct iwl_flush_queue_info (tid,
 *                                 queue_num, read_before_flush, read_after_flush, 8 bytes) and
 *                                 struct iwl_tx_path_flush_cmd_rsp, _VER_1 (the image declares 1):
 *                                 sta_id, num_flushed_queues, queues[16]: 4 + 16 * 8 = 132 bytes
 *   mvm/tx.c:2233-2256           iwl_mvm_flush_sta_tids: the station and the TID mask, the response
 *                                 wanted when the notification version is above 0
 *   mvm/tx.c:2263-2282           the response must be exactly sizeof(struct iwl_tx_path_flush_cmd_rsp)
 *                                 or the command fails; a count above the array is an error, a reply
 *                                 for another station is an error
 *   mvm/tx.c:2289-2305           every listed queue is reclaimed to its read_after_flush
 *                                 (iwl_mvm_tx_reclaim, :1925)
 */

/* The command for one station and a TID mask (mvm/tx.c:2236-2241); Size must be IWL_FLUSH_CMD_SIZE */
static inline
void
IwlFlushCmdBuild(
    unsigned char *Cmd,
    unsigned long Size,
    unsigned long StaId,
    unsigned short TidMask)
{
    if (Size < IWL_FLUSH_CMD_SIZE)
        return;
    Cmd[0] = (unsigned char)StaId;
    Cmd[1] = (unsigned char)(StaId >> 8);
    Cmd[2] = (unsigned char)(StaId >> 16);
    Cmd[3] = (unsigned char)(StaId >> 24);
    Cmd[4] = (unsigned char)TidMask;
    Cmd[5] = (unsigned char)(TidMask >> 8);
    Cmd[6] = 0;
    Cmd[7] = 0;
}

/* The queues a whole response lists for StaId: num_flushed_queues, 0 for a reply of any other
 * length than the whole response (mvm/tx.c:2266-2269: the reference fails the command on it), one
 * written for another station or one listing more than the array holds */
static inline
unsigned long
IwlFlushRspCount(
    const unsigned char *Rsp,
    unsigned long Length,
    unsigned long StaId)
{
    unsigned long Count;

    if (Length != IWL_FLUSH_RSP_SIZE)
        return 0;
    if ((unsigned long)(Rsp[IWL_FLUSH_RSP_STA_ID] | (Rsp[IWL_FLUSH_RSP_STA_ID + 1] << 8)) != StaId)
        return 0;
    Count = Rsp[IWL_FLUSH_RSP_COUNT] | (Rsp[IWL_FLUSH_RSP_COUNT + 1] << 8);
    return Count > IWL_FLUSH_QUEUE_RSP ? 0 : Count;
}

/* One listed queue (mvm/tx.c:2289-2305): its TID, its queue number and the read pointer before and
 * after the dump; 0 for a reply of any other length than the whole response, an index beyond the
 * array, or an entry that would not lie inside Length */
static inline
int
IwlFlushRspQueue(
    const unsigned char *Rsp,
    unsigned long Length,
    unsigned long Index,
    unsigned short *Tid,
    unsigned short *Queue,
    unsigned short *Before,
    unsigned short *After)
{
    const unsigned char *E;

    if (Length != IWL_FLUSH_RSP_SIZE || Index >= IWL_FLUSH_QUEUE_RSP)
        return 0;
    if (IWL_FLUSH_RSP_QUEUES + (Index + 1) * IWL_FLUSH_Q_SIZE > Length)
        return 0;
    E = Rsp + IWL_FLUSH_RSP_QUEUES + Index * IWL_FLUSH_Q_SIZE;
    *Tid = (unsigned short)(E[IWL_FLUSH_Q_TID] | (E[IWL_FLUSH_Q_TID + 1] << 8));
    *Queue = (unsigned short)(E[IWL_FLUSH_Q_QUEUE] | (E[IWL_FLUSH_Q_QUEUE + 1] << 8));
    *Before = (unsigned short)(E[IWL_FLUSH_Q_BEFORE] | (E[IWL_FLUSH_Q_BEFORE + 1] << 8));
    *After = (unsigned short)(E[IWL_FLUSH_Q_AFTER] | (E[IWL_FLUSH_Q_AFTER + 1] << 8));
    return 1;
}
