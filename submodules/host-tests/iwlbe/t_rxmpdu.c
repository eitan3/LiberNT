/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The RX MPDU descriptor's layout by notification version and the signal derived from
 *              its energies (iwlrxmpdu.h) against the reference (fw/api/rx.h, mvm/rxmq.c): the v3
 *              layout the image declares, the v1 one of version 4, the signal's S8_MIN and maximum
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwlrxmpdu.h"

/* the v3 offsets of iwlhw.h are the ones the layout hands out for the image's version 10 */
C_ASSERT(IWL_RX_MPDU_DESC_SIZE == 64 && IWL_RX_MPDU_ENERGY_A == 40 && IWL_RX_MPDU_ENERGY_B == 41 && IWL_RX_MPDU_CHANNEL == 42);
C_ASSERT(IWL_RX_MPDU_LEN == 0 && IWL_RX_MPDU_STATUS == 12 && IWL_RX_MPDU_PHY_BAND == 7);

static void TestLayout(void)
{
    IWL_RX_MPDU_LAYOUT Layout;

    /* fw/api/rx.h:544-643: VER_3 and VER_5 to VER_10 are one layout, 64 bytes, energies at DW12 */
    IwlRxMpduLayout(10, &Layout);
    assert(Layout.Size == 64 && Layout.EnergyA == 40 && Layout.EnergyB == 41 && Layout.Channel == 42);
    IwlRxMpduLayout(3, &Layout);
    assert(Layout.Size == 64 && Layout.EnergyA == 40 && Layout.Channel == 42);
    IwlRxMpduLayout(5, &Layout);
    assert(Layout.Size == 64 && Layout.EnergyA == 40);
    IwlRxMpduLayout(9, &Layout);
    assert(Layout.Size == 64 && Layout.EnergyB == 41);
    /* fw/api/rx.h:461-541: VER_4 is v1, 44 bytes, energies at DW10 */
    IwlRxMpduLayout(4, &Layout);
    assert(Layout.Size == 44 && Layout.EnergyA == 32 && Layout.EnergyB == 33 && Layout.Channel == 34);
    /* an undeclared version (99) or none (0): the family's v3 */
    IwlRxMpduLayout(99, &Layout);
    assert(Layout.Size == 64 && Layout.EnergyA == 40);
    IwlRxMpduLayout(0, &Layout);
    assert(Layout.Size == 64 && Layout.EnergyA == 40);
    printf("layout: version 10 (and 3, 5-10) is v3, 64 bytes, energies 40 41 channel 42; version 4 is v1, 44 bytes\n");
}

static void TestSignal(void)
{
    /* mvm/rxmq.c:310-312: energy negated, 0 is S8_MIN, the signal the greater of the two */
    assert(IwlRxMpduSignal(60, 65) == -60);
    assert(IwlRxMpduSignal(65, 60) == -60);
    assert(IwlRxMpduSignal(60, 60) == -60);
    assert(IwlRxMpduSignal(0, 65) == -65);
    assert(IwlRxMpduSignal(60, 0) == -60);
    assert(IwlRxMpduSignal(0, 0) == -128);
    assert(IwlRxMpduSignal(126, 127) == -126);
    assert(IwlRxMpduSignal(255, 1) == -1);
    /* an energy past 127 negates below S8_MIN; the absent chain's -128 is then the greater */
    assert(IwlRxMpduSignal(200, 0) == -128);
    /* the old reading, -(max(a, b)) with 0 as -100: the same whenever both chains report, and
     * -100 for a frame without any, where the reference has -128 */
    assert(IwlRxMpduSignal(48, 52) == -48 && IwlRxMpduSignal(48, 52) != -128);
    printf("signal: (60, 65) -60, (0, 65) -65, (0, 0) -128, (126, 127) -126\n");
}

static void TestFrames(void)
{
    unsigned char Buffer[128];
    IWL_RX_MPDU_LAYOUT Layout;
    unsigned long i;

    /* a v3 descriptor (the image's version 10): the frame follows 64 bytes, the energies and the
     * channel sit at 40, 41 and 42 whatever is at the v1 positions */
    memset(Buffer, 0, sizeof(Buffer));
    Buffer[0] = 0x40;  /* mpdu_len, little endian */
    Buffer[7] = 0x40;  /* mac_phy_band: the 5 GHz band in bits 6-7 */
    Buffer[12] = 0x03; /* status: CRC_OK | OVERRUN_OK */
    Buffer[32] = 0x11; Buffer[33] = 0x12; Buffer[34] = 0x63;   /* partial_hash / raw_xsum / mac_context */
    Buffer[40] = 48; Buffer[41] = 52; Buffer[42] = 36;        /* energy_a, energy_b, channel */
    memset(Buffer + 64, 0xA5, 64);
    IwlRxMpduLayout(10, &Layout);
    assert(Buffer[0] == 0x40 && Buffer[1] == 0x00);
    assert(IwlRxMpduSignal(Buffer[Layout.EnergyA], Buffer[Layout.EnergyB]) == -48);
    assert(Buffer[Layout.Channel] == 36 && Buffer[64] == 0xA5 && Buffer[Layout.Size] == 0xA5);

    /* a v1 descriptor (version 4): the frame follows 44 bytes; the bytes at the v3 positions are
     * the TSF, not energies */
    memset(Buffer, 0, sizeof(Buffer));
    Buffer[0] = 0x40;
    Buffer[32] = 61; Buffer[33] = 0; Buffer[34] = 11;
    Buffer[40] = 0x7e; Buffer[41] = 0x7f; Buffer[42] = 0x30;
    memset(Buffer + 44, 0xA5, 84);
    IwlRxMpduLayout(4, &Layout);
    assert(IwlRxMpduSignal(Buffer[Layout.EnergyA], Buffer[Layout.EnergyB]) == -61);
    assert(Buffer[Layout.Channel] == 11 && Buffer[Layout.Size] == 0xA5 && Buffer[43] == 0);
    for (i = 0; i < 128; i++)
        Buffer[i] = 0;
    printf("frames: a v3 frame reads its energies at 40 41 and its frame at 64; a v1 frame at 32 33 and 44\n");
}

int main(void)
{
    TestLayout();
    TestSignal();
    TestFrames();
    printf("iwlbe rxmpdu: the descriptor layout and the signal pinned, 3 tests passed\n");
    return 0;
}
