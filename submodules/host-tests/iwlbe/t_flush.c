/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The TXPATH_FLUSH command the driver sends for a station and the response it reads
 *              (iwlflush.h) against the reference's structures at the versions the shipped image
 *              declares (its TLV 48: command 2, notification 1), byte for byte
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

#include "iwlflush.h"

/* fw/api/commands.h:56, :156: TXPATH_FLUSH 0x1e is a legacy command, the header's group byte the
 * long group's (iwlhw.h IWL_CMD_HEADER_GROUP); the image declares cmd 2, ntf 1
 * (firmware-gl-c0-fm-c0-c109-cmd-versions.txt:157) */
C_ASSERT(IWL_CMD_TXPATH_FLUSH == 0x1e);
C_ASSERT(IWL_CMD_HEADER_GROUP(IWL_GRP_LONG) == 1);
/* struct iwl_tx_path_flush_cmd, TX_PATH_FLUSH_CMD_API_S_VER_2 (fw/api/tx.h:902-906): sta_id 0,
 * tid_mask 4, reserved 6: 8 bytes; struct iwl_tx_path_flush_cmd_rsp, _VER_1 (:920-925): sta_id 0,
 * num_flushed_queues 2, queues 4, IWL_TX_FLUSH_QUEUE_RSP 16 of struct iwl_flush_queue_info
 * (:914-919: tid 0, queue_num 2, read_before_flush 4, read_after_flush 6, 8 bytes): 68 bytes */
C_ASSERT(IWL_FLUSH_CMD_SIZE == 8 && IWL_FLUSH_RSP_SIZE == 68);
C_ASSERT(IWL_FLUSH_QUEUE_RSP == 16 && IWL_FLUSH_Q_SIZE == 8 && IWL_FLUSH_RSP_QUEUES + 16 * 8 == 68);
C_ASSERT(IWL_FLUSH_RSP_STA_ID == 0 && IWL_FLUSH_RSP_COUNT == 2 && IWL_FLUSH_RSP_QUEUES == 4);
C_ASSERT(IWL_FLUSH_Q_TID == 0 && IWL_FLUSH_Q_QUEUE == 2 && IWL_FLUSH_Q_BEFORE == 4 && IWL_FLUSH_Q_AFTER == 6);

/* the command as iwl_mvm_flush_sta_tids fills it (mvm/tx.c:2236-2241): the station id and every
 * TID (0xffff), the reserved word zero; a buffer too short is left alone */
static void TestCommand(void)
{
    unsigned char Cmd[8];
    unsigned int i;

    memset(Cmd, 0xAA, sizeof(Cmd));
    IwlFlushCmdBuild(Cmd, sizeof(Cmd), 0, 0xffff);
    assert(memcmp(Cmd, "\x00\x00\x00\x00\xff\xff\x00\x00", 8) == 0);

    IwlFlushCmdBuild(Cmd, sizeof(Cmd), 3, 0x0001);
    assert(memcmp(Cmd, "\x03\x00\x00\x00\x01\x00\x00\x00", 8) == 0);

    IwlFlushCmdBuild(Cmd, sizeof(Cmd), 0x01020304, 0x0506);
    assert(memcmp(Cmd, "\x04\x03\x02\x01\x06\x05\x00\x00", 8) == 0);

    for (i = 0; i < sizeof(Cmd); i++)
        Cmd[i] = 0x55;
    IwlFlushCmdBuild(Cmd, IWL_FLUSH_CMD_SIZE - 1, 0, 0xffff);
    for (i = 0; i < sizeof(Cmd); i++)
        assert(Cmd[i] == 0x55);
    printf("command: station 0 every tid 00 00 00 00 ff ff 00 00, 8 bytes\n");
}

/* the response as the driver reads it (mvm/tx.c:2270-2305): two queues listed, the data queue
 * dumped from 3 to 5 and the management queue at 1; a short reply, another station's reply, a count
 * past the array and an index past the count give nothing */
static void TestResponse(void)
{
    unsigned char Rsp[IWL_FLUSH_RSP_SIZE];
    unsigned short Tid, Queue, Before, After;

    memset(Rsp, 0, sizeof(Rsp));
    Rsp[IWL_FLUSH_RSP_STA_ID] = 0x00;
    Rsp[IWL_FLUSH_RSP_COUNT] = 0x02;
    /* queues[0]: tid 0, queue 2, read 3 -> 5 */
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_TID] = 0;
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_QUEUE] = 2;
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_BEFORE] = 3;
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_AFTER] = 5;
    /* queues[1]: tid 15, queue 1, read 1 -> 1 */
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_TID] = 15;
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_QUEUE] = 1;
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_BEFORE] = 1;
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_AFTER] = 1;

    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 2);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 0, &Tid, &Queue, &Before, &After) == 1);
    assert(Tid == 0 && Queue == 2 && Before == 3 && After == 5);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 1, &Tid, &Queue, &Before, &After) == 1);
    assert(Tid == 15 && Queue == 1 && Before == 1 && After == 1);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 2, &Tid, &Queue, &Before, &After) == 0);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), IWL_FLUSH_QUEUE_RSP, &Tid, &Queue, &Before, &After) == 0);

    /* the words are little endian: queue 0x0102 reads 258 */
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_QUEUE + 1] = 0x01;
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 0, &Tid, &Queue, &Before, &After) == 1 && Queue == 0x0102);
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_QUEUE + 1] = 0x00;

    /* a reply without the whole list (the notification of version 0 answers with the status alone),
     * one for another station, one listing more than the array: nothing is trusted */
    assert(IwlFlushRspCount(Rsp, 4, 0) == 0);
    assert(IwlFlushRspCount(Rsp, IWL_FLUSH_RSP_SIZE - 1, 0) == 0);
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 1) == 0);
    assert(IwlFlushRspQueue(Rsp, 67, 0, &Tid, &Queue, &Before, &After) == 0);
    Rsp[IWL_FLUSH_RSP_COUNT] = 17;
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 0);
    Rsp[IWL_FLUSH_RSP_COUNT] = 0;
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 0);

    printf("response: station 0, 2 queues (queue 2 tid 0 3->5, queue 1 tid 15 1->1), 68 bytes\n");
}

int main(void)
{
    TestCommand();
    TestResponse();
    printf("iwlbe flush: the TXPATH_FLUSH command and response pinned, 2 tests passed\n");
    return 0;
}
