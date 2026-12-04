/*
 * PROJECT:     LiberNT HDAudio Driver
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Codec verbs and answers of a pin complex's jack presence and its unsolicited responses
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

static inline ULONG
HdaCodecVerb(ULONG CodecAddress, ULONG NodeId, ULONG Verb, ULONG Payload)
{
    ASSERT(CodecAddress <= 0xF);
    ASSERT(NodeId <= 0xFF);
    ASSERT(Verb <= 0xFFF);
    ASSERT(Payload <= 0xFF);
    return (CodecAddress << 28) | (NodeId << 20) | (Verb << 8) | Payload;
}

static inline BOOLEAN
HdaWidgetUnsolicitedCapable(ULONG WidgetCapabilities)
{
    return (WidgetCapabilities & AC_WCAP_UNSOL_CAP) != 0;
}

static inline ULONG
HdaUnsolicitedEnableVerb(ULONG CodecAddress, ULONG NodeId, BOOLEAN Enable, UCHAR Tag)
{
    ASSERT(Tag <= AC_UNSOL_TAG);
    return HdaCodecVerb(CodecAddress, NodeId, AC_VERB_SET_UNSOLICITED_ENABLE, (Enable ? AC_USRSP_EN : 0) | Tag);
}

static inline UCHAR
HdaUnsolicitedResponseTag(ULONG Response)
{
    return (UCHAR)((Response >> AC_UNSOL_RES_TAG_SHIFT) & AC_UNSOL_TAG);
}

static inline BOOLEAN
HdaPinSensePresent(ULONG PinSense)
{
    return ((PinSense >> 31) & 0x1) != 0;
}
