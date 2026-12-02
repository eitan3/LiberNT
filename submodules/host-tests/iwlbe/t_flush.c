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
 * tid_mask 4, reserved 6: 8 bytes; struct iwl_tx_path_flush_cmd_rsp, _VER_1 (:930-934): sta_id 0,
 * num_flushed_queues 2, queues 4, IWL_TX_FLUSH_QUEUE_RSP 16 (:908) of struct iwl_flush_queue_info
 * (:917-922: tid 0, queue_num 2, read_before_flush 4, read_after_flush 6, 8 bytes): 4 + 16 * 8 =
 * 132 bytes, the only length the reference accepts (mvm/tx.c:2266-2269) */
C_ASSERT(IWL_FLUSH_CMD_SIZE == 8 && IWL_FLUSH_RSP_SIZE == 132);
C_ASSERT(IWL_FLUSH_RSP_SIZE == 4 + 16 * 8);
C_ASSERT(IWL_FLUSH_QUEUE_RSP == 16 && IWL_FLUSH_Q_SIZE == 8 && IWL_FLUSH_RSP_QUEUES + 16 * 8 == IWL_FLUSH_RSP_SIZE);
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

/* the response as the driver reads it (mvm/tx.c:2263-2305): two queues listed, the data queue
 * dumped from 3 to 5 and the management queue at 1; every slot of the fixed sixteen-slot array inside
 * the response, the last one ending at its last byte; a reply of another length, another station's
 * reply, a count past the array and an index past the array give nothing */
static void TestResponse(void)
{
    unsigned char Rsp[IWL_FLUSH_RSP_SIZE];
    unsigned short Tid, Queue, Before, After;
    unsigned int i;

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
    /* the reader indexes the whole sixteen-slot array: a slot beyond the count reads (as the zeros
     * it holds here) and the driver's loop to the count is what skips it; the array's end is its bound */
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 2, &Tid, &Queue, &Before, &After) == 1);
    assert(Tid == 0 && Queue == 0 && Before == 0 && After == 0);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), IWL_FLUSH_QUEUE_RSP, &Tid, &Queue, &Before, &After) == 0);

    /* the words are little endian: queue 0x0102 reads 258 */
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_QUEUE + 1] = 0x01;
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 0, &Tid, &Queue, &Before, &After) == 1 && Queue == 0x0102);
    Rsp[IWL_FLUSH_RSP_QUEUES + IWL_FLUSH_Q_QUEUE + 1] = 0x00;

    /* a reply of another length than the whole response (the notification of version 0 answers with
     * the status alone; 20 bytes is a header and two entries; 68 was the size this test once pinned,
     * a header and eight entries): no count and no entry, whatever the bytes say */
    assert(IwlFlushRspCount(Rsp, 4, 0) == 0);
    assert(IwlFlushRspCount(Rsp, 20, 0) == 0);
    assert(IwlFlushRspCount(Rsp, 68, 0) == 0);
    assert(IwlFlushRspCount(Rsp, IWL_FLUSH_RSP_SIZE - 1, 0) == 0);
    assert(IwlFlushRspQueue(Rsp, 20, 0, &Tid, &Queue, &Before, &After) == 0);
    assert(IwlFlushRspQueue(Rsp, 20, 1, &Tid, &Queue, &Before, &After) == 0);
    assert(IwlFlushRspQueue(Rsp, 20, 2, &Tid, &Queue, &Before, &After) == 0);
    assert(IwlFlushRspQueue(Rsp, 68, 7, &Tid, &Queue, &Before, &After) == 0);
    assert(IwlFlushRspQueue(Rsp, 68, 8, &Tid, &Queue, &Before, &After) == 0);
    assert(IwlFlushRspQueue(Rsp, IWL_FLUSH_RSP_SIZE - 1, 15, &Tid, &Queue, &Before, &After) == 0);

    /* one for another station, one listing more than the array: nothing is trusted */
    Rsp[IWL_FLUSH_RSP_STA_ID] = 0x01;
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 0);
    Rsp[IWL_FLUSH_RSP_STA_ID] = 0x00;
    Rsp[IWL_FLUSH_RSP_COUNT] = 17;
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 0);
    Rsp[IWL_FLUSH_RSP_COUNT] = 0;
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 0);

    /* the whole list: sixteen queues, the last of them (tid 7, queue 9, read 2 -> 6) lying inside the
     * response, its last byte the response's last byte */
    Rsp[IWL_FLUSH_RSP_COUNT] = 0x10;
    for (i = 0; i < IWL_FLUSH_QUEUE_RSP; i++)
    {
        Rsp[IWL_FLUSH_RSP_QUEUES + i * IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_TID] = (unsigned char)i;
        Rsp[IWL_FLUSH_RSP_QUEUES + i * IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_QUEUE] = (unsigned char)(20 + i);
        Rsp[IWL_FLUSH_RSP_QUEUES + i * IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_BEFORE] = (unsigned char)i;
        Rsp[IWL_FLUSH_RSP_QUEUES + i * IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_AFTER] = (unsigned char)(i + 1);
    }
    assert(IWL_FLUSH_RSP_QUEUES + 15 * IWL_FLUSH_Q_SIZE + IWL_FLUSH_Q_AFTER + 1 == IWL_FLUSH_RSP_SIZE - 1);
    assert(IwlFlushRspCount(Rsp, sizeof(Rsp), 0) == 16);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 15, &Tid, &Queue, &Before, &After) == 1);
    assert(Tid == 15 && Queue == 35 && Before == 15 && After == 16);
    assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), 16, &Tid, &Queue, &Before, &After) == 0);
    for (i = 0; i < IWL_FLUSH_QUEUE_RSP; i++)
    {
        assert(IwlFlushRspQueue(Rsp, sizeof(Rsp), i, &Tid, &Queue, &Before, &After) == 1);
        assert(Tid == i && Queue == 20 + i && Before == i && After == i + 1);
    }
    printf("response: station 0, 2 queues (queue 2 tid 0 3->5, queue 1 tid 15 1->1), 132 bytes; "
           "16 queues read to entry 15; 20 and 68 bytes give nothing\n");
}

int main(void)
{
    TestCommand();
    TestResponse();
    printf("iwlbe flush: the TXPATH_FLUSH command and response pinned, 2 tests passed\n");
    return 0;
}
