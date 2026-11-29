/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The iwlbe firmware image and PNVM parsers against the in-tree BE200 image
 *              (its layout, its section table, its IML, its SKU container) and against
 *              synthetic images for the rules the real file does not exercise
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ntddk.h"       /* the host shim: the parser's kernel types */
#include "fwparse.c"

#ifndef IWL_UCODE_IMAGE
#error IWL_UCODE_IMAGE must name the firmware image of the tree
#endif

static unsigned char *Image;
static ULONG ImageLength;
static NTSTATUS Status;

static void PutLe32(unsigned char *Data, ULONG Value)
{
    Data[0] = (UCHAR)Value;
    Data[1] = (UCHAR)(Value >> 8);
    Data[2] = (UCHAR)(Value >> 16);
    Data[3] = (UCHAR)(Value >> 24);
}

static void LoadImage(void)
{
    FILE *File = fopen(IWL_UCODE_IMAGE, "rb");
    size_t Read;

    assert(File != NULL);
    fseek(File, 0, SEEK_END);
    ImageLength = (ULONG)ftell(File);
    fseek(File, 0, SEEK_SET);
    Image = malloc(ImageLength);
    assert(Image != NULL);
    Read = fread(Image, 1, ImageLength, File);
    assert(Read == ImageLength);
    fclose(File);
}

static ULONG CountSections(const IWL_FIRMWARE *Fw, ULONG Start)
{
    ULONG i;

    for (i = Start; i < Fw->SectionCount; i++)
    {
        if (Fw->Sections[i].Offset == IWL_SEC_CPU_SEPARATOR || Fw->Sections[i].Offset == IWL_SEC_PAGING_SEPARATOR)
            break;
    }
    return i - Start;
}

static void TestInTreeImage(void)
{
    IWL_FIRMWARE Fw;
    ULONG i, NonZero = 0;

    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Image;
    Fw.FileLength = ImageLength;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);

    /* the header, the counts a first boot on real hardware printed, and the image's own facts */
    assert(Fw.Version == 109);
    assert(Fw.SectionCount == 69);
    assert(Fw.ImlLength == 13944);
    assert(Fw.PnvmLength == 295636);
    assert(Fw.PhyConfig == 0x00330018);
    assert(Fw.CalibFlow == 0x3d353fff && Fw.CalibEvent == 0x382252af); /* the DEF_CALIB TLV at 0x58 */
    for (i = 0; i < RTL_NUMBER_OF(Fw.Capabilities); i++)
        NonZero += Fw.Capabilities[i] != 0;
    assert(NonZero >= 1);

    /* the section table: 29 LMAC, the CPU separator, 19 UMAC, the paging separator, 19 paging blocks */
    assert(CountSections(&Fw, 0) == 29 && CountSections(&Fw, 30) == 19 && CountSections(&Fw, 50) == 19);
    assert(Fw.Sections[0].Offset == 0x00200000 && Fw.Sections[0].Length == 1656);
    assert(Fw.Sections[3].Offset == 0x00900000 && Fw.Sections[3].Length == 32768);
    assert(Fw.Sections[28].Offset == 0x00301400 && Fw.Sections[28].Length == 4096);
    /* the separators are sections of their own: the offset word plus one more word */
    assert(Fw.Sections[29].Offset == IWL_SEC_CPU_SEPARATOR && Fw.Sections[29].Length == 4);
    assert(Fw.Sections[30].Offset == 0x80200000 && Fw.Sections[30].Length == 1656);
    assert(Fw.Sections[48].Offset == 0x80410000 && Fw.Sections[48].Length == 26236);
    assert(Fw.Sections[49].Offset == IWL_SEC_PAGING_SEPARATOR && Fw.Sections[49].Length == 4);
    assert(Fw.Sections[50].Offset == 0x00000000 && Fw.Sections[50].Length == 1656);
    assert(Fw.Sections[68].Offset == 0x01088000 && Fw.Sections[68].Length == 4096);
    for (i = 0; i < Fw.SectionCount; i++)
    {
        if (Fw.Sections[i].Length)
        {
            /* every section's bytes lie inside the file, after its 4-byte offset word */
            assert(Fw.Sections[i].Data >= Image + IWL_UCODE_TLV_START && Fw.Sections[i].Data < Image + ImageLength);
            assert(Fw.Sections[i].Data + Fw.Sections[i].Length <= Image + ImageLength);
        }
    }

    /* the IML: 13944 bytes starting 06 00 00 00 50 00 00 00 */
    assert(Fw.Iml >= Image + IWL_UCODE_TLV_START && Fw.Iml + Fw.ImlLength <= Image + ImageLength);
    assert(Fw.Iml[0] == 0x06 && Fw.Iml[4] == 0x50 && Fw.Iml[1] == 0 && Fw.Iml[5] == 0);
    assert(Fw.Pnvm[0] == 0x40 && Fw.Pnvm[4] == 0x0c && Fw.Pnvm[8] == 0x20 && Fw.Pnvm[9] == 0x11); /* a SKU TLV of 12 bytes, 0x00051120 */
    printf("image: version 109, 69 sections (29/19/19), IML 13944, PNVM 295636, phy 0x00330018\n");

    /* the program-counter table the image carries (TLV 68): seven registers, their addresses
     * absolute, the UMAC and LMAC ones with the family's umac offset already added */
    assert(Fw.PcCount == 7);
    assert(strcmp((const char *)Fw.Pc[0].Name, "UMAC CURRENT PC") == 0 && Fw.Pc[0].Address == 0x00d05c18);
    assert(strcmp((const char *)Fw.Pc[1].Name, "LMAC1 CURRENT PC") == 0 && Fw.Pc[1].Address == 0x00d05c20);
    assert(strcmp((const char *)Fw.Pc[2].Name, "LMAC2 CURRENT PC") == 0 && Fw.Pc[2].Address == 0x00d05c24);
    assert(strcmp((const char *)Fw.Pc[3].Name, "UMAC CURRENT PC 1") == 0 && Fw.Pc[3].Address == 0x00d05c1c);
    assert(strcmp((const char *)Fw.Pc[4].Name, "TCM1 CURRENT PC") == 0 && Fw.Pc[4].Address == 0x00a0444c);
    assert(strcmp((const char *)Fw.Pc[5].Name, "RCM1 CURRENT PC") == 0 && Fw.Pc[5].Address == 0x00a0bd7c);
    assert(strcmp((const char *)Fw.Pc[6].Name, "RCM2 CURRENT PC") == 0 && Fw.Pc[6].Address == 0x00b0bd7c);
    for (i = 0; i < Fw.PcCount; i++)
        assert(Fw.Pc[i].Name >= Image + IWL_UCODE_TLV_START &&
               Fw.Pc[i].Name + IWL_PC_ENTRY_SIZE <= Image + ImageLength && (Fw.Pc[i].Address & 0xFF000000) == 0);
    printf("pc table: 7 registers, UMAC 0x00d05c18, LMAC1 0x00d05c20, LMAC2 0x00d05c24, TCM/RCM at 0x00a/0x00b\n");
}

static void TestPnvmOfTheImage(void)
{
    IWL_SECTION Chunks[IWL_PNVM_MAX_CHUNKS];
    const ULONG Sku[3] = { 0x00051120, 0, 0 };
    const ULONG Other[3] = { 0x00999999, 0, 0 };   /* the container carries twelve SKUs; this is none of them */
    ULONG Count, i;

    /* the container's first SKU, with the image's own hardware type and radio */
    Count = IwlParsePnvm(Image + 0x1b39d4, 295636, Sku, 0x47, 0x112, Chunks);
    assert(Count == 2);
    assert(Chunks[0].Length == 1656 && Chunks[1].Length == 28292);
    assert(Chunks[0].Offset == 0xCAFEDEAD && Chunks[1].Offset == 0xDEADCAFE); /* the offset word precedes each chunk */
    assert(Chunks[0].Data[0] == 0x06 && Chunks[0].Data[4] == 0x50);
    assert(Chunks[0].Data - Image == 0x1b39d4 + 52 + 8 + 4);
    assert(Chunks[1].Data - Image == 0x1b39d4 + 1720 + 8 + 4);

    /* another SKU, or another radio, gives nothing */
    Count = IwlParsePnvm(Image + 0x1b39d4, 295636, Other, 0x47, 0x112, Chunks);
    assert(Count == 0);
    Count = IwlParsePnvm(Image + 0x1b39d4, 295636, Sku, 0x47, 0x113, Chunks);
    assert(Count == 0);
    Count = IwlParsePnvm(Image + 0x1b39d4, 295636, Sku, 0x46, 0x112, Chunks);
    assert(Count == 0);
    for (i = 0; i < IWL_PNVM_MAX_CHUNKS; i++) assert(Chunks[i].Length == 0 || Chunks[i].Length > 4);

    /* the tenth SKU of the container is found too: the scan goes on past the earlier ones */
    Count = IwlParsePnvm(Image + 0x1b39d4, 295636, (const ULONG *)(Image + 0x1b39d4 + 150940 + 8), 0x47, 0x112, Chunks);
    assert(Count == 2 && Chunks[0].Length == 1656 && Chunks[1].Length == 14088 - 4);
    printf("pnvm: the image's SKU gives two chunks (1656 and 28292 bytes), a wrong SKU or radio none\n");
}

/* a container built here: every SKU word matters, the chunk carries its offset word, a skip word ends it */
static void TestPnvmSyntheticContainer(void)
{
    unsigned char Container[128];
    IWL_SECTION Chunks[IWL_PNVM_MAX_CHUNKS];
    const ULONG Sku[3] = { 0x11111111, 0x22222222, 0x33333333 };
    const ULONG Other[3] = { 0x11111111, 0x22222222, 0x44444444 };
    ULONG Count;

    memset(Container, 0, sizeof(Container));
    PutLe32(Container + 0, IWL_TLV_PNVM_SKU);           /* SKU */
    PutLe32(Container + 4, 12);
    PutLe32(Container + 8, Sku[0]);
    PutLe32(Container + 12, Sku[1]);
    PutLe32(Container + 16, Sku[2]);
    PutLe32(Container + 20, IWL_TLV_HW_TYPE);          /* hardware type: GL, FM */
    PutLe32(Container + 24, 12);
    PutLe32(Container + 28, 0x01120047);
    PutLe32(Container + 40, IWL_TLV_MEM_DESC);         /* a chunk with an offset word */
    PutLe32(Container + 44, 4 + 4 + 8);
    PutLe32(Container + 48, 0xDEADBEEF);
    PutLe32(Container + 52, 8);
    memcpy(Container + 56, "CHUNK001", 8);
    PutLe32(Container + 64, IWL_TLV_SEC_RT);           /* a skipped chunk */
    PutLe32(Container + 68, 8);
    PutLe32(Container + 72, IWL_PNVM_SKIP_SECTION);
    PutLe32(Container + 76, 0);

    Count = IwlParsePnvm(Container, sizeof(Container), Sku, 0x47, 0x112, Chunks);
    assert(Count == 1);
    assert(Chunks[0].Length == 8 && Chunks[0].Offset == 0xDEADBEEF);
    assert(memcmp(Chunks[0].Data, "CHUNK001", 8) == 0);
    Count = IwlParsePnvm(Container, sizeof(Container), Other, 0x47, 0x112, Chunks);
    assert(Count == 0);                                           /* the third word differs */
    Count = IwlParsePnvm(Container, sizeof(Container), Sku, 0x47, 0x113, Chunks);
    assert(Count == 0);
    printf("pnvm: a synthetic container: three SKU words, the offset word kept, a skipped chunk dropped\n");
}

static void TestRulesWithSyntheticImages(void)
{
    IWL_FIRMWARE Fw;
    unsigned char Small[256];
    ULONG Offset;

    memset(&Fw, 0, sizeof(Fw));
    /* a bad magic is refused */
    memset(Small, 0, sizeof(Small));
    Fw.File = Small; Fw.FileLength = sizeof(Small);
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_INVALID_IMAGE_FORMAT);
    /* a file shorter than the header is refused */
    Fw.FileLength = IWL_UCODE_TLV_START - 1;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_INVALID_IMAGE_FORMAT);

    /* a TLV whose length runs past the file is refused, even with a valid IML before it */
    memset(Small, 0, sizeof(Small));
    Fw.FileLength = 120;
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    PutLe32(Small + IWL_UCODE_TLV_START, IWL_TLV_IML);
    PutLe32(Small + IWL_UCODE_TLV_START + 4, 2);
    Small[IWL_UCODE_TLV_START + 8] = 0x06;
    PutLe32(Small + 100, IWL_TLV_SEC_RT);                     /* the IML's 2 bytes pad to 4 */
    PutLe32(Small + 104, 40);                                 /* 8 + 40 > 120 - 108 */
    PutLe32(Small + 108, 0);
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_INVALID_IMAGE_FORMAT);

    /* a section without an IML is refused */
    memset(Small, 0, sizeof(Small));
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    PutLe32(Small + IWL_UCODE_TLV_START, IWL_TLV_SEC_RT);
    PutLe32(Small + IWL_UCODE_TLV_START + 4, 4);
    PutLe32(Small + IWL_UCODE_TLV_START + 8, 0);
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_INVALID_IMAGE_FORMAT);

    /* alignment: a 1-byte section payload is padded to 4 before the next TLV */
    memset(Small, 0, sizeof(Small));
    Fw.FileLength = sizeof(Small);
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    Offset = IWL_UCODE_TLV_START;
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 5);
    PutLe32(Small + Offset + 8, 0x1234);
    Small[Offset + 12] = 0x5A;
    Offset += 8 + 8;
    PutLe32(Small + Offset, IWL_TLV_ENABLED_CAPABILITIES);
    PutLe32(Small + Offset + 4, 8);
    PutLe32(Small + Offset + 8, 3);
    PutLe32(Small + Offset + 12, 0xABCDEF01);
    Offset += 16;
    PutLe32(Small + Offset, IWL_TLV_IML);
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06;
    Small[Offset + 9] = 0x50;
    Offset += 8 + 4;                                           /* the 2 payload bytes pad to 4 */
    PutLe32(Small + Offset, IWL_TLV_ENABLED_CAPABILITIES); /* index past the array: dropped */
    PutLe32(Small + Offset + 4, 8);
    PutLe32(Small + Offset + 8, 99);
    PutLe32(Small + Offset + 12, 1);
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.SectionCount == 1 && Fw.Sections[0].Offset == 0x1234 && Fw.Sections[0].Length == 1);
    assert(Fw.Sections[0].Data[0] == 0x5A);
    assert(Fw.ImlLength == 2 && Fw.Iml[0] == 0x06 && Fw.Iml[1] == 0x50);
    assert(Fw.Capabilities[3] == 0xABCDEF01);
    for (Offset = 0; Offset < RTL_NUMBER_OF(Fw.Capabilities); Offset++)
        if (Offset != 3) assert(Fw.Capabilities[Offset] == 0);
    printf("rules: bad magic, short file, long TLV and a missing IML refused; TLVs padded to 4\n");
}

/* the program-counter table's rules on images built here: whole entries only, the name is the
 * image's own 32 bytes, the address follows them, and the table is capped */
static void TestPcTableRules(void)
{
    IWL_FIRMWARE Fw;
    unsigned char Small[IWL_UCODE_TLV_START + 8 + IWL_PC_ENTRY_SIZE * (IWL_PC_MAX + 1) + 8 + IWL_PC_ENTRY_SIZE - 1 + 8 + 4];
    ULONG Offset, i;

    memset(&Fw, 0, sizeof(Fw));
    memset(Small, 0, sizeof(Small));
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    Offset = IWL_UCODE_TLV_START;

    /* two whole entries and a 20-byte tail: the tail is not a register */
    PutLe32(Small + Offset, IWL_TLV_CURRENT_PC);
    PutLe32(Small + Offset + 4, 2 * IWL_PC_ENTRY_SIZE + 20);
    memcpy(Small + Offset + 8, "FIRST REGISTER", 15);
    PutLe32(Small + Offset + 8 + IWL_PC_NAME_LENGTH, 0x00d05c18);
    memcpy(Small + Offset + 8 + IWL_PC_ENTRY_SIZE, "SECOND", 7);
    PutLe32(Small + Offset + 8 + IWL_PC_ENTRY_SIZE + IWL_PC_NAME_LENGTH, 0x00a0444c);
    Offset += 8 + 2 * IWL_PC_ENTRY_SIZE + 20;
    PutLe32(Small + Offset, IWL_TLV_IML);                 /* the IML every image needs */
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06; Small[Offset + 9] = 0x50;
    Offset += 8 + 4;
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_INVALID_IMAGE_FORMAT);        /* no section yet */
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 4);
    Offset += 8 + 4;
    Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.PcCount == 2);
    assert(strcmp((const char *)Fw.Pc[0].Name, "FIRST REGISTER") == 0 && Fw.Pc[0].Address == 0x00d05c18);
    assert(strcmp((const char *)Fw.Pc[1].Name, "SECOND") == 0 && Fw.Pc[1].Address == 0x00a0444c);

    /* a table one byte short of a whole entry gives nothing */
    memset(&Fw, 0, sizeof(Fw));
    memset(Small, 0, sizeof(Small));
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    Offset = IWL_UCODE_TLV_START;
    PutLe32(Small + Offset, IWL_TLV_CURRENT_PC);
    PutLe32(Small + Offset + 4, IWL_PC_ENTRY_SIZE - 1);
    PutLe32(Small + Offset + 8 + IWL_PC_NAME_LENGTH - 1, 0x00d05c18);  /* a plausible address, one byte off */
    Offset += 8 + IWL_PC_ENTRY_SIZE;
    PutLe32(Small + Offset, IWL_TLV_IML);
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06; Small[Offset + 9] = 0x50;
    Offset += 8 + 4;
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 4);
    Offset += 8 + 4;
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS && Fw.PcCount == 0);

    /* the cap: one entry more than the table holds stops at the cap, the earlier ones intact */
    memset(&Fw, 0, sizeof(Fw));
    Offset = IWL_UCODE_TLV_START;
    PutLe32(Small + Offset, IWL_TLV_CURRENT_PC);
    PutLe32(Small + Offset + 4, IWL_PC_ENTRY_SIZE * (IWL_PC_MAX + 1));
    for (i = 0; i <= IWL_PC_MAX; i++)
    {
        PutLe32(Small + Offset + 8 + i * IWL_PC_ENTRY_SIZE + IWL_PC_NAME_LENGTH, 0x00a00000 + i);
    }
    Offset += 8 + IWL_PC_ENTRY_SIZE * (IWL_PC_MAX + 1);
    PutLe32(Small + Offset, IWL_TLV_IML);
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06; Small[Offset + 9] = 0x50;
    Offset += 8 + 4;
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 4);
    Offset += 8 + 4;
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.PcCount == IWL_PC_MAX && Fw.Pc[0].Address == 0x00a00000 && Fw.Pc[IWL_PC_MAX - 1].Address == 0x00a00000 + IWL_PC_MAX - 1);
    printf("pc table rules: a partial entry dropped, a short table empty, the cap held\n");
}

/* the command-version table the image carries (TLV 48): 244 entries, the versions of every
 * command and notification the driver uses, as the reference's decode of the same file lists them */
static void TestCmdVersionsOfTheImage(void)
{
    IWL_FIRMWARE Fw;
    ULONG i;

    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Image;
    Fw.FileLength = ImageLength;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.CmdVersionCount == 244);

    /* commands: a legacy command is looked up under the group the image declares it (1) */
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_TX_ANT_CONFIGURATION) == 1);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LONG, IWL_CMD_TX_ANT_CONFIGURATION) == 1);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_BT_CONFIG) == 6);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_POWER_TABLE) == 7);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_MCC_UPDATE) == 1);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_PHY_CONFIGURATION) == 3);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_PHY_CONTEXT) == 6);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LONG, IWL_CMD_SCAN_CFG) == 5);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LONG, IWL_CMD_SCAN_REQ_UMAC) == 18);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_SYSTEM, IWL_CMD_SOC_CONFIGURATION) == 2);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_SESSION_PROTECTION) == 2);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_MAC_CONFIG) == 4);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_LINK_CONFIG) == 9);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_STA_CONFIG) == 3);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_DATA_PATH, IWL_CMD_SCD_QUEUE_CONFIG) == 3);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_REGULATORY, IWL_CMD_NVM_ACCESS_COMPLETE) == 1);
    /* not declared: the init commands, the station removal, the legacy TX command's command
     * version under group 0, the alive notification's command version */
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_SYSTEM, IWL_CMD_INIT_EXTENDED_CFG) == IWL_FW_CMD_VER_UNKNOWN);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_INIT_COMPLETE) == IWL_FW_CMD_VER_UNKNOWN);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_STA_REMOVE) == IWL_FW_CMD_VER_UNKNOWN);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_ALIVE) == IWL_FW_CMD_VER_UNKNOWN);

    /* notifications: the group as the image declares them */
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_ALIVE) == 8);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_SCAN_COMPLETE_UMAC) == 1);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_SCAN_ITERATION_COMPLETE) == 3);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_RX_MPDU) == 10);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_TX) == 9);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LONG, IWL_CMD_TX) == 9);      /* declared under both groups */
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LONG, IWL_CMD_TX) == 12);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LONG, IWL_CMD_MCC_UPDATE) == 10);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_MISSED_BEACONS) == 5);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_MAC_CONF, IWL_CMD_SESSION_PROTECTION_NOTIF) == 3);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_DATA_PATH, IWL_CMD_SCD_QUEUE_CONFIG) == 2);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_REGULATORY, IWL_CMD_PNVM_INIT_COMPLETE) == 1);
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_MCC_UPDATE) == IWL_FW_CMD_VER_UNKNOWN);
    /* the MCC response header the driver parses with: the image declares notification version 10 */
    assert(IwlMccRespHeader(&Fw) == IWL_MCC_RESP_HEADER_V8);
    /* the alive notification's version is the one the SKU id offset is written for */
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, IWL_CMD_ALIVE) >= 6);
    for (i = 0; i < Fw.CmdVersionCount; i++)
        assert(Fw.CmdVersions[i].Group <= 0x14 && Fw.CmdVersions[i].CommandVersion <= 99 && Fw.CmdVersions[i].NotificationVersion <= 99);
    printf("cmd versions: 244 entries; ALIVE ntf 8, PHY_CFG 3, SCAN_REQ 18, LINK 9, MCC ntf 10, TX 12/9\n");
}

/* the table's rules on images built here: whole entries only, the fields in the file's order,
 * the table capped, a 99 declared version is "not declared" */
static void TestCmdVersionRules(void)
{
    IWL_FIRMWARE Fw;
    unsigned char Small[IWL_UCODE_TLV_START + 8 + 8 + 8 + 8 + IWL_FW_CMD_VERSION_ENTRY_SIZE * (IWL_FW_CMD_VERSION_MAX + 1) + 8 + 4 + 8 + 4];
    ULONG Offset, i;

    memset(&Fw, 0, sizeof(Fw));
    memset(Small, 0, sizeof(Small));
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    Offset = IWL_UCODE_TLV_START;
    /* two whole entries and a two-byte tail: the tail is not a declaration */
    PutLe32(Small + Offset, IWL_TLV_CMD_VERSIONS);
    PutLe32(Small + Offset + 4, 2 * IWL_FW_CMD_VERSION_ENTRY_SIZE + 2);
    Small[Offset + 8] = 0x1c; Small[Offset + 9] = 0x01; Small[Offset + 10] = 12; Small[Offset + 11] = 9;
    Small[Offset + 12] = 0x01; Small[Offset + 13] = 0x02; Small[Offset + 14] = 99; Small[Offset + 15] = 0;
    Small[Offset + 16] = 0x77; Small[Offset + 17] = 0xFF;
    Offset += 8 + 2 * IWL_FW_CMD_VERSION_ENTRY_SIZE + 4;          /* the 2 tail bytes pad to 4 */
    PutLe32(Small + Offset, IWL_TLV_ENABLED_CAPABILITIES);      /* no 11ax capability (89: word 2, bit 25) */
    PutLe32(Small + Offset + 4, 8);
    PutLe32(Small + Offset + 8, 2);
    PutLe32(Small + Offset + 12, 0);
    Offset += 16;
    PutLe32(Small + Offset, IWL_TLV_IML);
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06; Small[Offset + 9] = 0x50;
    Offset += 8 + 4;
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 4);
    Offset += 8 + 4;
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.CmdVersionCount == 2);
    assert(Fw.CmdVersions[0].Command == 0x1c && Fw.CmdVersions[0].Group == 1 && Fw.CmdVersions[0].CommandVersion == 12 && Fw.CmdVersions[0].NotificationVersion == 9);
    assert(Fw.CmdVersions[1].Command == 1 && Fw.CmdVersions[1].Group == 2 && Fw.CmdVersions[1].CommandVersion == 99 && Fw.CmdVersions[1].NotificationVersion == 0);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_LEGACY, 0x1c) == 12);          /* the legacy group looks under 1 */
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LEGACY, 0x1c) == IWL_FW_CMD_VER_UNKNOWN); /* notifications: the exact group */
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_LONG, 0x1c) == 9);
    assert(IwlFirmwareCmdVer(&Fw, IWL_GRP_SYSTEM, 0x01) == IWL_FW_CMD_VER_UNKNOWN);  /* a 99 is not declared */
    assert(IwlFirmwareNotifVer(&Fw, IWL_GRP_SYSTEM, 0x01) == 0);        /* a 0 notification version is a version */
    /* the MCC response header without a declared version and without the 11ax capability: v3 */
    assert(IwlMccRespHeader(&Fw) == IWL_MCC_RESP_HEADER_V3);
    /* with the 11ax capability (word 2, bit 25): v4; the capability TLV follows the padded table */
    PutLe32(Small + IWL_UCODE_TLV_START + 20 + 12, 1UL << (IWL_FW_CAPA_MCC_11AX % 32));
    PutLe32(Small + IWL_UCODE_TLV_START + 20 + 8, IWL_FW_CAPA_MCC_11AX / 32);
    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS && IwlMccRespHeader(&Fw) == IWL_MCC_RESP_HEADER_V4);
    /* with a declared notification version 10: v8, whatever the capability says */
    Small[IWL_UCODE_TLV_START + 12] = 0xc8; Small[IWL_UCODE_TLV_START + 13] = 0x01;
    Small[IWL_UCODE_TLV_START + 14] = 1; Small[IWL_UCODE_TLV_START + 15] = 10;
    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS && IwlMccRespHeader(&Fw) == IWL_MCC_RESP_HEADER_V8);
    Small[IWL_UCODE_TLV_START + 15] = 7;
    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS && IwlMccRespHeader(&Fw) == IWL_MCC_RESP_HEADER_V4);

    /* the cap: one entry more than the table holds stops at the cap, the earlier ones intact */
    memset(&Fw, 0, sizeof(Fw));
    memset(Small, 0, sizeof(Small));
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    Offset = IWL_UCODE_TLV_START;
    PutLe32(Small + Offset, IWL_TLV_CMD_VERSIONS);
    PutLe32(Small + Offset + 4, IWL_FW_CMD_VERSION_ENTRY_SIZE * (IWL_FW_CMD_VERSION_MAX + 1));
    for (i = 0; i <= IWL_FW_CMD_VERSION_MAX; i++)
        Small[Offset + 8 + i * IWL_FW_CMD_VERSION_ENTRY_SIZE + 1] = (unsigned char)i;
    Offset += 8 + IWL_FW_CMD_VERSION_ENTRY_SIZE * (IWL_FW_CMD_VERSION_MAX + 1);
    PutLe32(Small + Offset, IWL_TLV_IML);
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06; Small[Offset + 9] = 0x50;
    Offset += 8 + 4;
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 4);
    Offset += 8 + 4;
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.CmdVersionCount == IWL_FW_CMD_VERSION_MAX);
    assert(Fw.CmdVersions[0].Group == 0 && Fw.CmdVersions[IWL_FW_CMD_VERSION_MAX - 1].Group == ((IWL_FW_CMD_VERSION_MAX - 1) & 0xFF));
    printf("cmd version rules: a partial entry dropped, the fields in file order, 99 not declared, the cap held, the MCC header by version\n");
}

/* the error-table regions the image carries (TLV IWL_TLV_TYPE_REGIONS): the TCM and RCM tables at
 * the addresses the image declares, as the reference's reader of the same file lists them
 * (iwl-drv.c iwl_parse_dbg_tlv_assert_tables); the UMAC and LMAC ones come from ALIVE */
static void TestErrorTableRegions(void)
{
    IWL_FIRMWARE Fw;
    unsigned char Small[IWL_UCODE_TLV_START + 3 * (8 + IWL_REGION_SPECIAL_MEM_END) + 2 * (8 + 4)];
    ULONG Offset;

    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Image; Fw.FileLength = ImageLength;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.TcmErrorTable[0] == 0x00301400 && Fw.TcmErrorTable[1] == 0x0030e000);
    assert(Fw.RcmErrorTable[0] == 0x00302400 && Fw.RcmErrorTable[1] == 0x0030f000);

    /* a region built here: the address is base + offset without the cache-control bits, a region of
     * another type is not an error table, a TLV too short to hold a region is ignored */
    memset(Small, 0, sizeof(Small));
    PutLe32(Small + 4, IWL_UCODE_MAGIC);
    Offset = IWL_UCODE_TLV_START;
    PutLe32(Small + Offset, IWL_TLV_TYPE_REGIONS);
    PutLe32(Small + Offset + 4, IWL_REGION_SPECIAL_MEM_END);
    Small[Offset + 8 + IWL_REGION_TYPE] = IWL_REGION_SPECIAL_DEVICE_MEMORY;
    Small[Offset + 8 + IWL_REGION_SUB_TYPE] = IWL_REGION_SUB_TCM2_ERROR_TABLE;
    PutLe32(Small + Offset + 8 + IWL_REGION_SPECIAL_BASE, 0xC0301400);     /* the cache-control bits set */
    PutLe32(Small + Offset + 8 + IWL_REGION_SPECIAL_OFFSET, 0xcc00);
    Offset += 8 + IWL_REGION_SPECIAL_MEM_END;
    PutLe32(Small + Offset, IWL_TLV_TYPE_REGIONS);                        /* a region of another type */
    PutLe32(Small + Offset + 4, IWL_REGION_SPECIAL_MEM_END);
    Small[Offset + 8 + IWL_REGION_TYPE] = 9;                              /* DEVICE_MEMORY */
    Small[Offset + 8 + IWL_REGION_SUB_TYPE] = IWL_REGION_SUB_RCM1_ERROR_TABLE;
    PutLe32(Small + Offset + 8 + IWL_REGION_SPECIAL_BASE, 0x00302400);
    Offset += 8 + IWL_REGION_SPECIAL_MEM_END;
    PutLe32(Small + Offset, IWL_TLV_TYPE_REGIONS);                        /* too short to hold a region */
    PutLe32(Small + Offset + 4, IWL_REGION_SPECIAL_MEM_END - 1);
    Small[Offset + 8 + IWL_REGION_TYPE] = IWL_REGION_SPECIAL_DEVICE_MEMORY;
    Small[Offset + 8 + IWL_REGION_SUB_TYPE] = IWL_REGION_SUB_TCM1_ERROR_TABLE;
    PutLe32(Small + Offset + 8 + IWL_REGION_SPECIAL_BASE, 0x12345678);
    Offset += 8 + (((IWL_REGION_SPECIAL_MEM_END - 1) + 3) & ~3UL);
    PutLe32(Small + Offset, IWL_TLV_IML);
    PutLe32(Small + Offset + 4, 2);
    Small[Offset + 8] = 0x06; Small[Offset + 9] = 0x50;
    Offset += 8 + 4;
    PutLe32(Small + Offset, IWL_TLV_SEC_RT);
    PutLe32(Small + Offset + 4, 4);
    Offset += 8 + 4;
    memset(&Fw, 0, sizeof(Fw));
    Fw.File = Small; Fw.FileLength = Offset;
    Status = IwlParseFirmware(&Fw);
    assert(Status == STATUS_SUCCESS);
    assert(Fw.TcmErrorTable[0] == 0 && Fw.TcmErrorTable[1] == 0x0030e000);
    assert(Fw.RcmErrorTable[0] == 0 && Fw.RcmErrorTable[1] == 0);
    printf("error tables: tcm 0x00301400/0x0030e000 rcm 0x00302400/0x0030f000 from the file; base+offset masked, other types and short regions ignored\n");
}

int main(void)
{
    LoadImage();
    TestInTreeImage();
    TestPnvmOfTheImage();
    TestPnvmSyntheticContainer();
    TestRulesWithSyntheticImages();
    TestPcTableRules();
    TestCmdVersionsOfTheImage();
    TestCmdVersionRules();
    TestErrorTableRegions();
    printf("iwlbe fwparse: 8 tests passed\n");
    free(Image);
    return 0;
}
