/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The iwlbe boot structures byte for byte: the peripheral scratch and the
 *              context information the ROM reads, against the layouts of the reference
 *              headers and the counts of the in-tree firmware image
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
#include "iwlboot.h"

C_ASSERT(IWL_PS_VERSION == 0 && IWL_PS_CONTROL == 8 && IWL_PS_PNVM == 16 && IWL_PS_HWM == 32);
C_ASSERT(IWL_PS_RBD == 48 && IWL_PS_REDUCE_POWER == 60 && IWL_PS_STEP == 76 && IWL_PS_DRAM == 124);
C_ASSERT(IWL_PS_DRAM_LMAC == 636 && IWL_PS_DRAM_VIRTUAL == 1148 && IWL_PS_SIZE_COMMON == 1660 && IWL_PS_SIZE == 1724);
C_ASSERT(IWL_CI2_PRPH_INFO == 8 && IWL_CI2_CR_HEAD == 16 && IWL_CI2_TR_TAIL == 24 && IWL_CI2_CR_TAIL == 32);
C_ASSERT(IWL_CI2_MTR_BASE == 52 && IWL_CI2_MCR_BASE == 60 && IWL_CI2_MTR_SIZE == 68 && IWL_CI2_MCR_SIZE == 70);
C_ASSERT(IWL_CI2_PRPH_SCRATCH == 88 && IWL_CI2_PRPH_SCRATCH_SIZE == 96 && IWL_CI2_SIZE == 104);

static unsigned char Scratch[4096], Info[4096];
static unsigned long long Lmac[IWL_CI_DRAM_ENTRIES + 10], Umac[IWL_CI_DRAM_ENTRIES], Paging[IWL_CI_DRAM_ENTRIES];

static unsigned int Get16(const unsigned char *p) { return IwlBootGetLe16(p); }
static unsigned long long Get64(const unsigned char *p) { return IwlBootGetLe32(p) | ((unsigned long long)IwlBootGetLe32(p + 4) << 32); }

static void TestScratchLayout(void)
{
    unsigned int i;

    /* the image's own counts: 29 LMAC, 19 UMAC, 19 paging sections (69 with the separators) */
    for (i = 0; i < 29; i++) Lmac[i] = 0x0000000111110000ULL + i;
    for (i = 0; i < 19; i++) Umac[i] = 0x0000000122220000ULL + i;
    for (i = 0; i < 19; i++) Paging[i] = 0x0000000133330000ULL + i;
    memset(Scratch, 0xA5, sizeof(Scratch));
    IwlBootPrphScratch(Scratch, 0x472, 0x0000000123456780ULL, Lmac, 29, Umac, 19, Paging, 19);

    assert(Scratch[0] == 0x72 && Scratch[1] == 0x04);          /* mac id: the hardware revision */
    assert(Get16(Scratch + 2) == 0);                            /* version 0 */
    assert(Get16(Scratch + 4) == 431);                          /* size in dwords: 1724 / 4 */
    assert(Get16(Scratch + 6) == 0);
    assert(IwlBootGetLe32(Scratch + IWL_PS_CONTROL) == 0x000F0000); /* BIT(16) 4 K, BIT(17) MTR mode, bits 18-19 the 256-byte format */
    for (i = 12; i < 48; i++) assert(Scratch[i] == 0);          /* pnvm, hwm: empty */
    assert(Get64(Scratch + IWL_PS_RBD) == 0x0000000123456780ULL);
    for (i = 48 + 8; i < IWL_PS_DRAM; i++) assert(Scratch[i] == 0);
    for (i = 0; i < 29; i++) assert(Get64(Scratch + IWL_PS_DRAM_LMAC + 8 * i) == Lmac[i]);
    for (i = 29; i < 64; i++) assert(Get64(Scratch + IWL_PS_DRAM_LMAC + 8 * i) == 0);
    for (i = 0; i < 19; i++) assert(Get64(Scratch + IWL_PS_DRAM_UMAC + 8 * i) == Umac[i]);
    for (i = 19; i < 64; i++) assert(Get64(Scratch + IWL_PS_DRAM_UMAC + 8 * i) == 0);
    for (i = 0; i < 19; i++) assert(Get64(Scratch + IWL_PS_DRAM_VIRTUAL + 8 * i) == Paging[i]);
    for (i = 19; i < 64; i++) assert(Get64(Scratch + IWL_PS_DRAM_VIRTUAL + 8 * i) == 0);
    for (i = IWL_PS_SIZE; i < sizeof(Scratch); i++) assert(Scratch[i] == 0xA5); /* nothing past the structure */
    printf("scratch: 1724 bytes as the ROM reads them, mac id 0x472, 431 dwords, control 0x000F0000\n");
}

static void TestScratchCountCap(void)
{
    unsigned int i;

    for (i = 0; i < IWL_CI_DRAM_ENTRIES + 10; i++) Lmac[i] = 0x1000 + i;
    memset(Scratch, 0, sizeof(Scratch));
    IwlBootPrphScratch(Scratch, 0x472, 1, Lmac, IWL_CI_DRAM_ENTRIES + 10, Umac, 0, Paging, 0);
    for (i = 0; i < IWL_CI_DRAM_ENTRIES; i++) assert(Get64(Scratch + IWL_PS_DRAM_LMAC + 8 * i) == 0x1000 + i);
    assert(Get64(Scratch + IWL_PS_DRAM_UMAC) == 0);              /* the excess never ran into the UMAC array */
    printf("scratch: a count past 64 entries stops at the array\n");
}

static void TestContextInfoLayout(void)
{
    unsigned int i;

    memset(Info, 0xA5, sizeof(Info));
    /* what the driver passes: the info page, the scratch, the status word, the two tails in the
     * second half of the info page, the command ring (128 entries) and the used ring (8192: the
     * reference's doubled count for this family, mcr_size = ilog2(8192) = 13) */
    IwlBootContextInfo(Info, 0x0000000200001000ULL, 0x0000000200002000ULL, 0x0000000200003000ULL,
                       0x0000000200001000ULL + 2048, 0x0000000200001000ULL + 3072,
                       0x0000000200004000ULL, 0x0000000200005000ULL, 4, 13);
    assert(Get16(Info + 0) == 0 && Get16(Info + 2) == 0 && IwlBootGetLe32(Info + 4) == 0);
    assert(Get64(Info + IWL_CI2_PRPH_INFO) == 0x0000000200001000ULL);
    assert(Get64(Info + IWL_CI2_CR_HEAD) == 0x0000000200003000ULL);
    assert(Get64(Info + IWL_CI2_TR_TAIL) == 0x0000000200001800ULL);
    assert(Get64(Info + IWL_CI2_CR_TAIL) == 0x0000000200001C00ULL);
    for (i = 40; i < 52; i++) assert(Info[i] == 0);             /* tr head, the index sizes */
    assert(Get64(Info + IWL_CI2_MTR_BASE) == 0x0000000200004000ULL);
    assert(Get64(Info + IWL_CI2_MCR_BASE) == 0x0000000200005000ULL);
    assert(Get16(Info + IWL_CI2_MTR_SIZE) == 4);
    assert(Get16(Info + IWL_CI2_MCR_SIZE) == 13);
    for (i = 72; i < 88; i++) assert(Info[i] == 0);             /* vectors and the ring header sizes */
    assert(Get64(Info + IWL_CI2_PRPH_SCRATCH) == 0x0000000200002000ULL);
    assert(IwlBootGetLe32(Info + IWL_CI2_PRPH_SCRATCH_SIZE) == 1660); /* without the FSEQ entries */
    assert(IwlBootGetLe32(Info + 100) == 0);
    for (i = IWL_CI2_SIZE; i < sizeof(Info); i++) assert(Info[i] == 0xA5);
    printf("context: 104 bytes, mtr 4 mcr 13, scratch size 1660\n");
}

static void TestVersionBytes(void)
{
    /* the reference's version block for this device, byte by byte */
    static const unsigned char Expected[12] = { 0x72, 0x04, 0, 0, 0xAF, 0x01, 0, 0, 0x00, 0x00, 0x0F, 0x00 };

    memset(Scratch, 0, sizeof(Scratch));
    IwlBootPrphScratch(Scratch, 0x472, 0, Lmac, 0, Umac, 0, Paging, 0);
    assert(memcmp(Scratch, Expected, sizeof(Expected)) == 0);
    printf("scratch: the first 12 bytes are 72 04 00 00 af 01 00 00 00 00 0f 00\n");
}

int main(void)
{
    TestScratchLayout();
    TestScratchCountCap();
    TestContextInfoLayout();
    TestVersionBytes();
    printf("iwlbe ctxt: 4 tests passed\n");
    return 0;
}
