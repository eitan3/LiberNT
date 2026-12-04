/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The HDAudio driver's jack verbs and answers checked against the High Definition Audio Specification
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <stdio.h>
#include <stdlib.h>

typedef unsigned int ULONG;
typedef unsigned char UCHAR;
typedef unsigned char BOOLEAN;
#define TRUE 1
#define FALSE 0
#define ASSERT(x) do { if (!(x)) { fprintf(stderr, "assertion failed: %s\n", #x); abort(); } } while (0)

#include "hda_verbs.h"
#include "hdaudio_jack.h"

static int Failures;
static int Checks;

static void
check(int condition, const char *what, unsigned long got, unsigned long expected)
{
    Checks++;
    if (!condition)
    {
        Failures++;
        printf("FAIL: %s: got %#lx, expected %#lx\n", what, got, expected);
    }
}

static void
test_unsolicited_capable(void)
{
    const ULONG PinComplex = 0x4u << 20;

    check(HdaWidgetUnsolicitedCapable(PinComplex | (1u << 7)), "widget capabilities bit 7 (Unsol Capable)", 0, 1);
    check(!HdaWidgetUnsolicitedCapable(PinComplex), "pin complex without Unsol Capable", 1, 0);
    check(!HdaWidgetUnsolicitedCapable(PinComplex | (1u << 8)), "bit 8 (Conn List) alone", 1, 0);
    check(HdaWidgetUnsolicitedCapable(0x00400581u), "stereo pin complex with Unsol Capable and Conn List", 0, 1);
}

static void
test_unsolicited_enable_verb(void)
{
    ULONG Verb;

    Verb = HdaUnsolicitedEnableVerb(0, 0x21, TRUE, 2);
    check(Verb == 0x02170882u, "verb 708h: bit 7 enables, bits 5:0 tag; codec 0 node 21h tag 2", Verb, 0x02170882u);
    Verb = HdaUnsolicitedEnableVerb(2, 0x14, TRUE, 0);
    check(Verb == 0x21470880u, "enable, codec 2 node 14h tag 0", Verb, 0x21470880u);
    Verb = HdaUnsolicitedEnableVerb(0, 0x21, TRUE, 63);
    check(Verb == 0x021708BFu, "enable, tag 63", Verb, 0x021708BFu);
    Verb = HdaUnsolicitedEnableVerb(0, 0x21, FALSE, 5);
    check(Verb == 0x02170805u, "disable keeps the tag", Verb, 0x02170805u);
}

static void
test_unsolicited_response(void)
{
    check(HdaUnsolicitedResponseTag(0x08000000u) == 2, "unsolicited response tag in bits 31:26, 08000000h", HdaUnsolicitedResponseTag(0x08000000u), 2);
    check(HdaUnsolicitedResponseTag(0xFC000000u) == 63, "tag of FC000000h", HdaUnsolicitedResponseTag(0xFC000000u), 63);
    check(HdaUnsolicitedResponseTag(0x03FFFFFFu) == 0, "tag of 03FFFFFFh", HdaUnsolicitedResponseTag(0x03FFFFFFu), 0);
}

static void
test_pin_sense(void)
{
    check(HdaPinSensePresent(0x80000000u), "verb F09h bit 31 Presence Detect, 80000000h", 0, 1);
    check(!HdaPinSensePresent(0x7FFFFFFFu), "pin sense 7FFFFFFFh", 1, 0);
    check(HdaPinSensePresent(0xC0000000u), "pin sense C0000000h (ELD valid)", 0, 1);
}

int
main(void)
{
    test_unsolicited_capable();
    test_unsolicited_enable_verb();
    test_unsolicited_response();
    test_pin_sense();
    printf("hdaudiojack: %d checks, %d failures\n", Checks, Failures);
    return Failures ? 1 : 0;
}
