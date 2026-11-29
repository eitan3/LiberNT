/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The decode of the firmware's UMAC and LMAC error tables (iwlerr.h) against the
 *              reference's layouts (fw/dump.c) and assert names (fw/img.c): the tables of a
 *              recorded LINK_CONFIG assert, the blank tables of a firmware that never asserted,
 *              and the name lookup's CPU nibble
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwlerr.h"

/* fw/dump.c: struct iwl_umac_error_event_table is 15 words, struct iwl_error_event_table 38 */
C_ASSERT(IWL_ERR_UMAC_WORDS == 15 && IWL_ERR_LMAC_WORDS == 38);
C_ASSERT(IWL_ERR_UMAC_CMD_HEADER == 13 && IWL_ERR_UMAC_MAJOR == 9 && IWL_ERR_UMAC_ILINK2 == 5);
C_ASSERT(IWL_ERR_LMAC_ERROR_ID == 1 && IWL_ERR_LMAC_ILINK2 == 6 && IWL_ERR_LMAC_DATA1 == 7);
C_ASSERT(IWL_ERR_LMAC_HCMD == 23 && IWL_ERR_LMAC_LAST_CMD_ID == 29 && IWL_ERR_LMAC_FLOW_HANDLER == 37);
C_ASSERT(IWL_FW_SYSASSERT_CPU_MASK == 0xF0000000u && IWL_FW_SYSASSERT_PNVM_MISSING == 0x0010070Du);

/* the tables of a recorded assert: the UMAC died handling the LINK_CONFIG command of a join
 * (sequence 0x000e, group 3, command 0x09), the LMAC reports the UMAC's fatal NMI */
static const unsigned long UmacAssert[IWL_ERR_UMAC_WORDS] =
{
    0x00000007, 0x2010330f, 0x00000000, 0xc00808c2, 0x02cfa379, 0x01033b7c, 0x00000000,
    0xdeadbeef, 0xdeadbeef, 0x0000006d, 0xb165461c, 0x02cfc572, 0xd00d6e1c, 0x000e0309, 0x00000000
};
static const unsigned long LmacAssert[IWL_ERR_LMAC_WORDS] =
{
    0x00000006, 0x00000071, 0x00a082f0, 0x00000000, 0x002c4718, 0x002b9534, 0x002b9534, 0x00015eea,
    0x00000010, 0x00000000, 0x00000000, 0x02cd0696, 0x00000000, 0x00000000, 0x02cfc57a, 0x00000001
    /* words 16-37 were not recorded: zeros */
};

static void TestNames(void)
{
    /* fw/img.c:89-111 advanced_lookup, the numbers as the lookup compares them (the CPU nibble masked) */
    assert(strcmp(IwlFwAssertName(0x34), "NMI_INTERRUPT_WDG") == 0);
    assert(strcmp(IwlFwAssertName(0x35), "SYSASSERT") == 0);
    assert(strcmp(IwlFwAssertName(0x38), "BAD_COMMAND") == 0);
    assert(strcmp(IwlFwAssertName(0x39), "BAD_COMMAND") == 0);
    assert(strcmp(IwlFwAssertName(0x70), "NMI_INTERRUPT_LMAC_FATAL") == 0);
    assert(strcmp(IwlFwAssertName(0x71), "NMI_INTERRUPT_UMAC_FATAL") == 0);
    assert(strcmp(IwlFwAssertName(0x73), "NMI_INTERRUPT_OTHER_LMAC_FATAL") == 0);
    assert(strcmp(IwlFwAssertName(0x88), "NMI_INTERRUPT_PREG") == 0);
    assert(strcmp(IwlFwAssertName(0x0010070d), "PNVM_MISSING") == 0);
    /* the CPU nibble is ignored: 0x20000034 is the watchdog with CPU 2 in the nibble */
    assert(strcmp(IwlFwAssertName(0x20000034), "NMI_INTERRUPT_WDG") == 0);
    /* no entry: the lookup's last, ADVANCED_SYSASSERT (fw/img.c:122-123) */
    assert(strcmp(IwlFwAssertName(0x2010330f), "ADVANCED_SYSASSERT") == 0);
    assert(strcmp(IwlFwAssertName(0), "ADVANCED_SYSASSERT") == 0);
    assert(strcmp(IwlFwAssertName(0x72), "ADVANCED_SYSASSERT") == 0);
    /* the entry before the last is 0x88; the lookup stops before the last entry, so 0x88 is named */
    assert(strcmp(IwlFwAssertName(0x89), "ADVANCED_SYSASSERT") == 0);
    printf("names: 0x71 NMI_INTERRUPT_UMAC_FATAL, 0x2010330f ADVANCED_SYSASSERT, the CPU nibble ignored\n");
}

static void TestRecordedAssert(void)
{
    IWL_FW_ASSERT Decoded;
    int Asserted;

    Asserted = IwlFwAssertDecode(UmacAssert, IWL_ERR_UMAC_WORDS, LmacAssert, 16, &Decoded);
    assert(Asserted == 1);
    assert(Decoded.UmacValid == 1 && Decoded.UmacId == 0x2010330f);
    assert(strcmp(Decoded.UmacName, "ADVANCED_SYSASSERT") == 0);
    assert(Decoded.UmacIlLink2 == 0x01033b7c && Decoded.UmacData1 == 0 && Decoded.UmacData2 == 0xdeadbeef);
    assert(Decoded.UmacData3 == 0xdeadbeef);
    assert(Decoded.UmacMajor == 109);                 /* the image's core release */
    assert(Decoded.UmacCmdHeader == 0x000e0309);
    assert(IwlFwErrCmdSequence(Decoded.UmacCmdHeader) == 0x000e);
    assert(IwlFwErrCmdGroup(Decoded.UmacCmdHeader) == 3);
    assert(IwlFwErrCmdId(Decoded.UmacCmdHeader) == 0x09);
    assert(Decoded.LmacValid == 1 && Decoded.LmacId == 0x71);
    assert(strcmp(Decoded.LmacName, "NMI_INTERRUPT_UMAC_FATAL") == 0);
    assert(Decoded.LmacIlLink2 == 0x002b9534 && Decoded.LmacData1 == 0x00015eea);
    assert(Decoded.LmacData2 == 0x00000010 && Decoded.LmacData3 == 0);
    printf("assert: umac valid 7 id 0x2010330f ADVANCED_SYSASSERT ilink2 0x01033b7c data 0x0 0xdeadbeef 0xdeadbeef "
           "major 109 last cmd 0x000e0309 = seq 0x000e group 3 cmd 0x09; lmac valid 6 id 0x71 NMI_INTERRUPT_UMAC_FATAL "
           "ilink2 0x002b9534 data 0x00015eea 0x10 0x0\n");
}

static void TestBlankTables(void)
{
    IWL_FW_ASSERT Decoded;
    unsigned long Blank[38];
    unsigned int i;
    int Asserted;

    for (i = 0; i < 38; i++)
        Blank[i] = 0;
    /* the tables of a firmware that never asserted: all zero, nothing decoded as an assert */
    Asserted = IwlFwAssertDecode(Blank, IWL_ERR_UMAC_WORDS, Blank, IWL_ERR_LMAC_WORDS, &Decoded);
    assert(Asserted == 0);
    assert(Decoded.UmacValid == 0 && Decoded.LmacValid == 0 && Decoded.UmacCmdHeader == 0);
    /* a UMAC table alone: the LMAC one blank */
    Asserted = IwlFwAssertDecode(UmacAssert, IWL_ERR_UMAC_WORDS, Blank, IWL_ERR_LMAC_WORDS, &Decoded);
    assert(Asserted == 1 && Decoded.UmacValid == 1 && Decoded.LmacValid == 0);
    /* an LMAC table alone */
    Asserted = IwlFwAssertDecode(Blank, IWL_ERR_UMAC_WORDS, LmacAssert, IWL_ERR_LMAC_WORDS, &Decoded);
    assert(Asserted == 1 && Decoded.UmacValid == 0 && Decoded.UmacCmdHeader == 0 && Decoded.LmacValid == 1);
    /* the driver reads 16 words of each table: the UMAC's command word at 13 is among them */
    Asserted = IwlFwAssertDecode(UmacAssert, 16, LmacAssert, 16, &Decoded);
    assert(Asserted == 1 && Decoded.UmacCmdHeader == 0x000e0309);
    /* a table cut before its command word: the word stays 0 */
    Asserted = IwlFwAssertDecode(UmacAssert, 13, Blank, 0, &Decoded);
    assert(Asserted == 1 && Decoded.UmacCmdHeader == 0 && Decoded.UmacMajor == 109);
    /* a table cut before its error id: valid alone */
    Asserted = IwlFwAssertDecode(UmacAssert, 1, Blank, 0, &Decoded);
    assert(Asserted == 0 && Decoded.UmacValid == 0);
    /* nothing read at all */
    Asserted = IwlFwAssertDecode(NULL, 0, NULL, 0, &Decoded);
    assert(Asserted == 0);
    printf("blank: two zero tables decode to no assert; one table alone is an assert; a cut table keeps its read words\n");
}

int main(void)
{
    TestNames();
    TestRecordedAssert();
    TestBlankTables();
    printf("iwlbe err: the error-table decode pinned, 3 tests passed\n");
    return 0;
}
