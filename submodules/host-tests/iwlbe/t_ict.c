/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The interrupt-cause table's reader (iwlict.h) on a plain table: a cause with its
 *              zero terminator, several entries, the saved index, the wrap-around, the all-ones
 *              word and the reference's bit layout of the table against CSR_INT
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
#include "iwlict.h"

C_ASSERT(IWL_ICT_SHIFT == 12 && IWL_ICT_SIZE == 4096 && IWL_ICT_COUNT == 1024);
C_ASSERT(CSR_DRAM_INT_TBL_REG == 0x0A0);
C_ASSERT(CSR_DRAM_INT_TBL_ENABLE == 0x80000000 && CSR_DRAM_INT_TBL_WRITE_POINTER == 0x10000000 &&
         CSR_DRAM_INT_TBL_WRAP_CHECK == 0x08000000);

static uint32_t Table[IWL_ICT_COUNT];

int main(void)
{
    unsigned int Index, Cause;

    /* the register: the address above bit 12 with ENABLE, WRITE_POINTER and WRAP_CHECK */
    assert(IwlIctRegister(0x12345000ULL) == 0x98012345U);
    assert(IwlIctRegister(0x7FFFF000ULL) == 0x9807FFFFU);
    assert(IwlIctRegister(0x1000ULL) == 0x98000001U);

    /* nothing at the index: nothing, and the index stays */
    memset(Table, 0, sizeof(Table));
    Index = 7;
    assert(IwlIctCause(Table, &Index) == 0 && Index == 7);

    /* one receive cause and its zero terminator: CSR_INT's bit 31, the entry cleared, the index
     * stopped on the zero entry */
    Table[0] = 0x8000;
    Index = 0;
    assert(IwlIctCause(Table, &Index) == 0x80000000U);
    assert(Table[0] == 0 && Index == 1);

    /* several entries up to the first zero: bits 0-7 as they are, bits 8-15 at 24-31 */
    Table[3] = 0x0200;
    Table[4] = 0x0004;
    Index = 3;
    assert(IwlIctCause(Table, &Index) == 0x02000004U);
    assert(Table[3] == 0 && Table[4] == 0 && Index == 5);
    Table[6] = 0x0800;
    Table[7] = 0x0008;
    Table[8] = 0;
    Index = 6;
    assert(IwlIctCause(Table, &Index) == 0x08000008U && Index == 8);

    /* the saved index is honored: a zero there is the end, whatever stands after it */
    Table[10] = 0;
    Table[11] = 0x0001;
    Index = 10;
    assert(IwlIctCause(Table, &Index) == 0 && Index == 10);
    Index = 11;
    assert(IwlIctCause(Table, &Index) == 0x0001U && Index == 12);

    /* the wrap-around: the last entry, then the first, then the zero */
    memset(Table, 0, sizeof(Table));
    Table[IWL_ICT_COUNT - 1] = 0x8000;
    Table[0] = 0x0002;
    Index = IWL_ICT_COUNT - 1;
    assert(IwlIctCause(Table, &Index) == 0x80000002U);
    assert(Table[IWL_ICT_COUNT - 1] == 0 && Table[0] == 0 && Index == 1);

    /* a word of all ones is ignored */
    memset(Table, 0, sizeof(Table));
    Table[7] = 0xFFFFFFFFU;
    Index = 7;
    assert(IwlIctCause(Table, &Index) == 0 && Index == 8);

    /* the reference's workaround: bits 18 or 19 standing count as the receive bit */
    memset(Table, 0, sizeof(Table));
    Table[9] = 0x40000;
    Table[10] = 0xC0001;
    Table[11] = 0;
    Index = 9;
    assert(IwlIctCause(Table, &Index) == 0x80000001U && Index == 11);

    /* a full table without a zero: the loop ends after the whole table, the index is back */
    memset(Table, 0xFF, sizeof(Table));
    Index = 0;
    Cause = IwlIctCause(Table, &Index);
    assert(Index == 0 && Cause == 0);

    printf("iwlbe.ict: table reader ok\n");
    return 0;
}
