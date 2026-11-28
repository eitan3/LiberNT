/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The iwlbe receive engine's register sequence on a fake bus: every write in
 *              order, with literal addresses and values from the reference registers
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

typedef enum { BUS_GRAB, BUS_RELEASE, BUS_W32, BUS_W8, BUS_PRPH_W } KIND;

typedef struct
{
    KIND Kind;
    unsigned int Address;
    unsigned long long Value;
} ENTRY, *PENTRY;

static ENTRY Log[64];
static int Count;
static int GrabFails;
static int ReadCount;

static void Note(KIND Kind, unsigned int Address, unsigned long long Value)
{
    assert(Count < (int)(sizeof(Log) / sizeof(Log[0])));
    Log[Count].Kind = Kind;
    Log[Count].Address = Address;
    Log[Count].Value = Value;
    Count++;
}

/* What a correctly built bus carries, and what the last callback received: the inlines
 * of iwlboot.h pass Bus->Context, so a sequence that goes through the bus cannot hand a
 * callback the wrong argument (the first real device's page fault was a direct call with
 * the bus structure for the adapter, which this fake bus used to ignore). */
static int TheContext;
static void *SeenContext;

static void FakeWrite32(void *Context, unsigned int Offset, unsigned int Value)
{
    SeenContext = Context;
    Note(BUS_W32, Offset, Value);
}

static unsigned int FakeRead32(void *Context, unsigned int Offset)
{
    SeenContext = Context;
    return Offset == 0x24 ? 0x0a1000c1 : 0;
}

static void FakeWrite8(void *Context, unsigned int Offset, unsigned char Value)
{
    SeenContext = Context;
    Note(BUS_W8, Offset, Value);
}

static void FakeWritePrph(void *Context, unsigned int Address, unsigned int Value)
{
    SeenContext = Context;
    Note(BUS_PRPH_W, Address, Value);
}

static unsigned int FakeReadPrph(void *Context, unsigned int Address)
{
    SeenContext = Context;
    /* the first dword of a 64-bit read answers 0x11111111, the second 0x22222222;
     * the DMA configuration reads back the enabled value */
    ReadCount++;
    return Address == 0xA09820 ? 0x87940000 : ReadCount == 1 ? 0x11111111 : 0x22222222;
}

static int FakeGrab(void *Context)
{
    SeenContext = Context;
    Note(BUS_GRAB, 0, 0);
    return !GrabFails;
}

static void FakeRelease(void *Context)
{
    SeenContext = Context;
    Note(BUS_RELEASE, 0, 0);
}

static const IWL_BUS FakeBus = {
    &TheContext, FakeWrite32, FakeRead32, FakeWrite8, FakeWritePrph, FakeReadPrph, FakeGrab, FakeRelease,
};

/* The reference sequence: iwl_pcie_rx_mq_hw_init for one queue, addresses and values
 * literal so that a wrong register number in iwlhw.h fails here */
static const ENTRY Golden[] = {
    { BUS_GRAB,       0x000,           0 },
    { BUS_PRPH_W, 0xA09820,           0 },  /* RFH_RXF_DMA_CFG: stop Rx DMA */
    { BUS_PRPH_W, 0xA0980C,           0 },  /* RFH_RXF_RXQ_ACTIVE: queues off */
    { BUS_PRPH_W, 0xA08000, 0x23456780 },  /* free ring base, low then high */
    { BUS_PRPH_W, 0xA08004, 0x00000001 },
    { BUS_PRPH_W, 0xA08100, 0x2345a980 },  /* used ring base */
    { BUS_PRPH_W, 0xA08104, 0x00000001 },
    { BUS_PRPH_W, 0xA08200, 0x2345d100 },  /* status write pointer */
    { BUS_PRPH_W, 0xA08204, 0x00000001 },
    { BUS_PRPH_W, 0xA08080,           0 },  /* free write index */
    { BUS_PRPH_W, 0xA080C0,           0 },  /* free read index */
    { BUS_PRPH_W, 0xA08180,           0 },  /* used write index */
    { BUS_PRPH_W, 0xA09820, 0x87940000 },  /* enable: 4 K, min 4/8, drop too large, 512 RBDs */
    { BUS_PRPH_W, 0xA09800, 0x00000013 },  /* GEN_CFG: snoops, queue 0, 128-byte chunks */
    { BUS_PRPH_W, 0xA0980C, 0x00010001 },  /* queue 0 active */
    { BUS_RELEASE,    0x000,           0 },
    { BUS_W8,         0x004, 0x00000040 },  /* coalescing default, one byte */
};

static void TestGoldenSequence(void)
{
    int i;

    Count = 0;
    GrabFails = 0;
    assert(IwlRxHwProgram((PIWL_BUS)&FakeBus, 0x0000000123456780ULL, 0x000000012345a980ULL,
                          0x000000012345d100ULL) == 1);
    assert(Count == (int)(sizeof(Golden) / sizeof(Golden[0])));
    for (i = 0; i < Count; i++)
    {
        assert(Log[i].Kind == Golden[i].Kind);
        assert(Log[i].Address == Golden[i].Address);
        assert(Log[i].Value == Golden[i].Value);
    }
    printf("rx hw: %d writes in the reference order, dma_cfg 0x87940000 gen_cfg 0x13 active 0x10001\n", Count);
}

static void TestNoAccessWritesNothing(void)
{
    Count = 0;
    GrabFails = 1;
    assert(IwlRxHwProgram((PIWL_BUS)&FakeBus, 1, 2, 3) == 0);
    assert(Count == 1 && Log[0].Kind == BUS_GRAB);
    printf("rx hw: no NIC access, nothing written\n");
}

static void TestWidePeripheralAccess(void)
{
    unsigned long long Value;

    Count = 0;
    IwlBusWritePrph64((PIWL_BUS)&FakeBus, 0xA08200, 0x8877665544332211ULL);
    assert(Count == 2);
    assert(Log[0].Address == 0xA08200 && Log[0].Value == 0x44332211);
    assert(Log[1].Address == 0xA08204 && Log[1].Value == 0x88776655);
    ReadCount = 0;
    Value = IwlBusReadPrph64((PIWL_BUS)&FakeBus, 0xA08000);
    assert(Value == 0x2222222211111111ULL);
    printf("rx hw: a 64-bit peripheral access is the low dword then the high dword\n");
}

/* The plain peripheral read is the bus's too, and every callback receives the context its
 * bus carries: the inlines pass Bus->Context, so the argument can only be right */
static void TestTheBusPassesItsContext(void)
{
    IWL_BUS Other = FakeBus;

    Count = 0;
    ReadCount = 0;
    assert(IwlBusReadPrph((PIWL_BUS)&FakeBus, 0xA09820) == 0x87940000);
    assert(SeenContext == &TheContext && Count == 0);
    (void)IwlBusReadPrph64((PIWL_BUS)&FakeBus, 0xA08000);
    assert(SeenContext == &TheContext);
    IwlBusWritePrph64((PIWL_BUS)&FakeBus, 0xA08200, 1);
    assert(SeenContext == &TheContext);
    Count = 0;
    GrabFails = 0;
    assert(IwlRxHwProgram((PIWL_BUS)&FakeBus, 1, 2, 3) == 1);
    assert(SeenContext == &TheContext);

    /* a copy of the bus carries the same context; a bus built with another one passes that */
    (void)IwlBusReadPrph(&Other, 0xA0980C);
    assert(SeenContext == &TheContext);
    Other.Context = &Other;
    (void)IwlBusReadPrph(&Other, 0xA0980C);
    assert(SeenContext == &Other);
    printf("bus: the plain read is the bus's, and every callback gets the context its bus carries\n");
}

static void TestLittleEndianHelpers(void)
{
    unsigned char Buffer[8];

    memset(Buffer, 0, sizeof(Buffer));
    IwlBootPutLe64(Buffer, 0x1122334455667788ULL);
    assert(Buffer[0] == 0x88 && Buffer[1] == 0x77 && Buffer[2] == 0x66 && Buffer[3] == 0x55);
    assert(Buffer[4] == 0x44 && Buffer[5] == 0x33 && Buffer[6] == 0x22 && Buffer[7] == 0x11);
    assert(IwlBootGetLe32(Buffer) == 0x55667788 && IwlBootGetLe32(Buffer + 4) == 0x11223344);
    IwlBootPutLe16(Buffer + 6, 0xabcd);
    assert(Buffer[6] == 0xcd && Buffer[7] == 0xab);
    assert(IwlBootGetLe16(Buffer + 6) == 0xabcd);
    printf("boot: the little-endian helpers agree with the byte order the device takes\n");
}

int main(void)
{
    TestGoldenSequence();
    TestNoAccessWritesNothing();
    TestWidePeripheralAccess();
    TestTheBusPassesItsContext();
    TestLittleEndianHelpers();
    printf("iwlbe rx hw: 5 tests passed\n");
    return 0;
}
