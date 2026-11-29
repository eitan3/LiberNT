/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The iwlbe register bus of iwlboot.h on a fake bus: the 64-bit peripheral access
 *              and the context every callback receives (the inlines of iwlboot.h pass the
 *              context the bus carries, so a read through the bus cannot hand a callback the
 *              wrong argument), and the little-endian builders' helpers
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

static void Note(KIND Kind, unsigned int Address, unsigned long long Value)
{
    assert(Count < (int)(sizeof(Log) / sizeof(Log[0])));
    Log[Count].Kind = Kind;
    Log[Count].Address = Address;
    Log[Count].Value = Value;
    Count++;
}

/* What a correctly built bus carries, and what the last callback received: the inlines
 * of iwlboot.h pass Bus->Context, so a read through the bus cannot hand a callback the
 * wrong argument (the first real device's page fault was a direct call with the bus
 * structure for the adapter, which this fake bus used to ignore). */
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
    /* the low dword of a 64-bit register answers 0x11111111, the high dword 0x22222222 */
    return (Address & 4) ? 0x22222222 : 0x11111111;
}

static int FakeGrab(void *Context)
{
    SeenContext = Context;
    Note(BUS_GRAB, 0, 0);
    return 1;
}

static void FakeRelease(void *Context)
{
    SeenContext = Context;
    Note(BUS_RELEASE, 0, 0);
}

static const IWL_BUS FakeBus = {
    &TheContext, FakeWrite32, FakeRead32, FakeWrite8, FakeWritePrph, FakeReadPrph, FakeGrab, FakeRelease,
};

static void TestWidePeripheralAccess(void)
{
    unsigned long long Value;

    IwlBusWritePrph64((PIWL_BUS)&FakeBus, 0xA08200, 0x8877665544332211ULL);
    assert(Count == 2);
    assert(Log[0].Address == 0xA08200 && Log[0].Value == 0x44332211);
    assert(Log[1].Address == 0xA08204 && Log[1].Value == 0x88776655);
    Value = IwlBusReadPrph64((PIWL_BUS)&FakeBus, 0xA08000);
    assert(Value == 0x2222222211111111ULL);
    printf("bus: a 64-bit peripheral access is the low dword then the high dword\n");
}

/* Every callback receives the context its bus carries: the inlines pass Bus->Context, so the
 * argument can only be right, for a copy of a bus and for a bus built around another context */
static void TestTheBusPassesItsContext(void)
{
    IWL_BUS Other = FakeBus;

    Count = 0;
    (void)IwlBusReadPrph((PIWL_BUS)&FakeBus, 0xD05C00);
    assert(SeenContext == &TheContext && Count == 0);
    (void)IwlBusReadPrph64((PIWL_BUS)&FakeBus, 0xD038C0);
    assert(SeenContext == &TheContext);
    IwlBusWritePrph64((PIWL_BUS)&FakeBus, 0xD05C00, 1);
    assert(SeenContext == &TheContext);

    /* a copy of the bus carries the same context; a bus built with another one passes that */
    (void)IwlBusReadPrph(&Other, 0xD05C00);
    assert(SeenContext == &TheContext);
    Other.Context = &Other;
    (void)IwlBusReadPrph(&Other, 0xD05C00);
    assert(SeenContext == &Other);

    /* the hold and the release are the bus's too, and reach it with its context */
    assert(FakeBus.GrabNicAccess(FakeBus.Context) == 1 && SeenContext == &TheContext && Log[Count - 1].Kind == BUS_GRAB);
    FakeBus.ReleaseNicAccess(FakeBus.Context);
    assert(SeenContext == &TheContext && Log[Count - 1].Kind == BUS_RELEASE);
    printf("bus: every callback gets the context its bus carries\n");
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
    TestWidePeripheralAccess();
    TestTheBusPassesItsContext();
    TestLittleEndianHelpers();
    printf("iwlbe bus: 3 tests passed\n");
    return 0;
}
