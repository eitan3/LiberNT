/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The firmware's error-event tables and assert names, free of NDIS so the host tests
 *              can pin the decode against the reference's
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

/*
 * Sources (LICENSING.md rule 7: interfaces and data formats dictated by function, re-declared
 * from the Linux iwlwifi files named per block, GPL-2.0 OR BSD-3-Clause, definitions only):
 *   fw/dump.c        struct iwl_umac_error_event_table (:78-94) and struct iwl_error_event_table
 *                    (:23-61, LOG_ERROR_TABLE_API_S_VER_3), the tables read word by word from
 *                    device memory, so a word index below is the field's position in the struct;
 *                    the dump prints the error id with its name, interruptlink2 and data1-3 of
 *                    each table and the UMAC's last host cmd (iwl_fwrt_dump_umac_error_log
 *                    :101-131, iwl_fwrt_dump_lmac_error_log :190-198)
 *   fw/img.h:292     FW_SYSASSERT_CPU_MASK, the nibble the name lookup ignores
 *   fw/img.c:89-125  the names of advanced_lookup and iwl_fw_lookup_assert_desc
 */

/* The UMAC error table: 15 words */
#define IWL_ERR_UMAC_VALID             0
#define IWL_ERR_UMAC_ERROR_ID          1
#define IWL_ERR_UMAC_BLINK1            2
#define IWL_ERR_UMAC_BLINK2            3
#define IWL_ERR_UMAC_ILINK1            4
#define IWL_ERR_UMAC_ILINK2            5
#define IWL_ERR_UMAC_DATA1             6
#define IWL_ERR_UMAC_DATA2             7
#define IWL_ERR_UMAC_DATA3             8
#define IWL_ERR_UMAC_MAJOR             9
#define IWL_ERR_UMAC_MINOR             10
#define IWL_ERR_UMAC_FRAME_POINTER     11
#define IWL_ERR_UMAC_STACK_POINTER     12
#define IWL_ERR_UMAC_CMD_HEADER        13  /* the latest host command sent to the UMAC */
#define IWL_ERR_UMAC_NIC_ISR_PREF      14
#define IWL_ERR_UMAC_WORDS             15

/* The LMAC error table: 38 words */
#define IWL_ERR_LMAC_VALID             0
#define IWL_ERR_LMAC_ERROR_ID          1
#define IWL_ERR_LMAC_TRM_HW_STATUS0    2
#define IWL_ERR_LMAC_TRM_HW_STATUS1    3
#define IWL_ERR_LMAC_BLINK2            4
#define IWL_ERR_LMAC_ILINK1            5
#define IWL_ERR_LMAC_ILINK2            6
#define IWL_ERR_LMAC_DATA1             7
#define IWL_ERR_LMAC_DATA2             8
#define IWL_ERR_LMAC_DATA3             9
#define IWL_ERR_LMAC_BCON_TIME         10
#define IWL_ERR_LMAC_TSF_LOW           11
#define IWL_ERR_LMAC_TSF_HI            12
#define IWL_ERR_LMAC_GP1               13
#define IWL_ERR_LMAC_GP2               14
#define IWL_ERR_LMAC_FW_REV_TYPE       15
#define IWL_ERR_LMAC_MAJOR             16
#define IWL_ERR_LMAC_MINOR             17
#define IWL_ERR_LMAC_HW_VER            18
#define IWL_ERR_LMAC_BRD_VER           19
#define IWL_ERR_LMAC_LOG_PC            20
#define IWL_ERR_LMAC_FRAME_PTR         21
#define IWL_ERR_LMAC_STACK_PTR         22
#define IWL_ERR_LMAC_HCMD              23
#define IWL_ERR_LMAC_ISR0              24
#define IWL_ERR_LMAC_ISR1              25
#define IWL_ERR_LMAC_ISR2              26
#define IWL_ERR_LMAC_ISR3              27
#define IWL_ERR_LMAC_ISR4              28
#define IWL_ERR_LMAC_LAST_CMD_ID       29
#define IWL_ERR_LMAC_WAIT_EVENT        30
#define IWL_ERR_LMAC_L2P_CONTROL       31
#define IWL_ERR_LMAC_L2P_DURATION      32
#define IWL_ERR_LMAC_L2P_MHVALID       33
#define IWL_ERR_LMAC_L2P_ADDR_MATCH    34
#define IWL_ERR_LMAC_LMPM_PMG_SEL      35
#define IWL_ERR_LMAC_U_TIMESTAMP       36
#define IWL_ERR_LMAC_FLOW_HANDLER      37
#define IWL_ERR_LMAC_WORDS             38

/* fw/img.h:292, fw/img.c:111 */
#define IWL_FW_SYSASSERT_CPU_MASK      0xF0000000u
#define IWL_FW_SYSASSERT_PNVM_MISSING  0x0010070Du

/*
 * The name the reference gives an error id (fw/img.c:114-125 iwl_fw_lookup_assert_desc): the
 * table's entry whose number equals the id without its CPU nibble, else ADVANCED_SYSASSERT, the
 * table's last entry, which the lookup returns when nothing matched.  The names and numbers are
 * advanced_lookup of fw/img.c:89-111 in its order.
 */
static inline
const char *
IwlFwAssertName(
    unsigned long ErrorId)
{
    static const struct { const char *Name; unsigned long Num; } Table[] =
    {
        { "NMI_INTERRUPT_WDG", 0x34 },
        { "SYSASSERT", 0x35 },
        { "UCODE_VERSION_MISMATCH", 0x37 },
        { "BAD_COMMAND", 0x38 },
        { "BAD_COMMAND", 0x39 },
        { "NMI_INTERRUPT_DATA_ACTION_PT", 0x3C },
        { "FATAL_ERROR", 0x3D },
        { "NMI_TRM_HW_ERR", 0x46 },
        { "NMI_INTERRUPT_TRM", 0x4C },
        { "NMI_INTERRUPT_BREAK_POINT", 0x54 },
        { "NMI_INTERRUPT_WDG_RXF_FULL", 0x5C },
        { "NMI_INTERRUPT_WDG_NO_RBD_RXF_FULL", 0x64 },
        { "NMI_INTERRUPT_HOST", 0x66 },
        { "NMI_INTERRUPT_LMAC_FATAL", 0x70 },
        { "NMI_INTERRUPT_UMAC_FATAL", 0x71 },
        { "NMI_INTERRUPT_OTHER_LMAC_FATAL", 0x73 },
        { "NMI_INTERRUPT_ACTION_PT", 0x7C },
        { "NMI_INTERRUPT_UNKNOWN", 0x84 },
        { "NMI_INTERRUPT_INST_ACTION_PT", 0x86 },
        { "NMI_INTERRUPT_PREG", 0x88 },
        { "PNVM_MISSING", IWL_FW_SYSASSERT_PNVM_MISSING },
    };
    unsigned int i;

    for (i = 0; i < sizeof(Table) / sizeof(Table[0]); i++)
        if (Table[i].Num == (ErrorId & ~IWL_FW_SYSASSERT_CPU_MASK))
            return Table[i].Name;
    return "ADVANCED_SYSASSERT";
}

/* The UMAC table's command-header word: the host command the UMAC was handling, the wide command
 * header's fields as the transport builds them (fw/api/cmdhdr.h:115-122: cmd, group_id, sequence):
 * the id in bits 0-7, the group in 8-15 and the sequence in 16-31.  The reference prints the word
 * raw; the split is read off the driver's own `cmd sent` line of the same command, whose
 * sequence, group and id are the word's three fields (trans.c IwlSendCommand). */
#define IwlFwErrCmdId(Header)         ((Header) & 0xFFu)
#define IwlFwErrCmdGroup(Header)      (((Header) >> 8) & 0xFFu)
#define IwlFwErrCmdSequence(Header)   (((Header) >> 16) & 0xFFFFu)

/* What the two tables say, as the reference's dump names it: valid 0 = the table was never
 * written (a table of zeros); the error ids with their names; the UMAC's last host command */
typedef struct _IWL_FW_ASSERT
{
    int UmacValid;              /* the UMAC table's valid word, 0 = unwritten */
    unsigned long UmacId;
    const char *UmacName;
    unsigned long UmacIlLink2;
    unsigned long UmacData1;
    unsigned long UmacData2;
    unsigned long UmacData3;
    unsigned long UmacMajor;
    unsigned long UmacCmdHeader; /* 0 = the UMAC table has no command word */
    int LmacValid;              /* the LMAC table's valid word, 0 = unwritten */
    unsigned long LmacId;
    const char *LmacName;
    unsigned long LmacIlLink2;
    unsigned long LmacData1;
    unsigned long LmacData2;
    unsigned long LmacData3;
} IWL_FW_ASSERT, *PIWL_FW_ASSERT;

/*
 * Decode the UMAC and LMAC error tables as read from the device (UmacWords and LmacWords words,
 * at most IWL_ERR_UMAC_WORDS and IWL_ERR_LMAC_WORDS are read: a shorter table leaves its fields
 * zero).  Returns 1 when either table was written (its valid word nonzero), the firmware
 * asserted; 0 when both are blank.
 */
static inline
int
IwlFwAssertDecode(
    const unsigned long *Umac,
    unsigned int UmacWords,
    const unsigned long *Lmac,
    unsigned int LmacWords,
    IWL_FW_ASSERT *Out)
{
    Out->UmacValid = 0;
    Out->UmacId = 0;
    Out->UmacName = IwlFwAssertName(0);
    Out->UmacIlLink2 = 0;
    Out->UmacData1 = 0;
    Out->UmacData2 = 0;
    Out->UmacData3 = 0;
    Out->UmacMajor = 0;
    Out->UmacCmdHeader = 0;
    Out->LmacValid = 0;
    Out->LmacId = 0;
    Out->LmacName = IwlFwAssertName(0);
    Out->LmacIlLink2 = 0;
    Out->LmacData1 = 0;
    Out->LmacData2 = 0;
    Out->LmacData3 = 0;

    if (UmacWords > IWL_ERR_UMAC_ERROR_ID)
    {
        Out->UmacValid = Umac[IWL_ERR_UMAC_VALID] != 0;
        Out->UmacId = Umac[IWL_ERR_UMAC_ERROR_ID];
        Out->UmacName = IwlFwAssertName(Out->UmacId);
    }
    if (Out->UmacValid)
    {
        if (UmacWords > IWL_ERR_UMAC_ILINK2)
            Out->UmacIlLink2 = Umac[IWL_ERR_UMAC_ILINK2];
        if (UmacWords > IWL_ERR_UMAC_DATA3)
        {
            Out->UmacData1 = Umac[IWL_ERR_UMAC_DATA1];
            Out->UmacData2 = Umac[IWL_ERR_UMAC_DATA2];
            Out->UmacData3 = Umac[IWL_ERR_UMAC_DATA3];
        }
        if (UmacWords > IWL_ERR_UMAC_MAJOR)
            Out->UmacMajor = Umac[IWL_ERR_UMAC_MAJOR];
        if (UmacWords > IWL_ERR_UMAC_CMD_HEADER)
            Out->UmacCmdHeader = Umac[IWL_ERR_UMAC_CMD_HEADER];
    }

    if (LmacWords > IWL_ERR_LMAC_ERROR_ID)
    {
        Out->LmacValid = Lmac[IWL_ERR_LMAC_VALID] != 0;
        Out->LmacId = Lmac[IWL_ERR_LMAC_ERROR_ID];
        Out->LmacName = IwlFwAssertName(Out->LmacId);
    }
    if (Out->LmacValid && LmacWords > IWL_ERR_LMAC_DATA3)
    {
        Out->LmacIlLink2 = Lmac[IWL_ERR_LMAC_ILINK2];
        Out->LmacData1 = Lmac[IWL_ERR_LMAC_DATA1];
        Out->LmacData2 = Lmac[IWL_ERR_LMAC_DATA2];
        Out->LmacData3 = Lmac[IWL_ERR_LMAC_DATA3];
    }

    return Out->UmacValid || Out->LmacValid;
}
