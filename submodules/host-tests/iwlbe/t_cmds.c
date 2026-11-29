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

/* ALIVE, UCODE_ALIVE_NTFY_API_S_VER_8 (fw/api/alive.h): struct iwl_alive_ntf is 152 bytes; the SKU
 * id the PNVM lookup needs follows the two 48-byte LMAC blocks and the 16-byte UMAC block */
C_ASSERT(IWL_ALIVE_SIZE == 152);
C_ASSERT(IWL_ALIVE_STATUS_OK == 0xCAFE);
C_ASSERT(IWL_ALIVE_SKU_ID == 4 + 2 * 48 + 16);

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
    printf("iwlbe cmds: 1 test passed\n");
    return 0;
}
