/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Offsets in KEXCEPTION_FRAME for the assembly code of ke.amd64_callback_return, which checks them
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define ExXmm6 0x30
#define ExXmm7 0x40
#define ExXmm8 0x50
#define ExXmm9 0x60
#define ExXmm10 0x70
#define ExXmm11 0x80
#define ExXmm12 0x90
#define ExXmm13 0xA0
#define ExXmm14 0xB0
#define ExXmm15 0xC0
#define ExRbp 0xF8
#define ExRbx 0x100
#define ExRdi 0x108
#define ExRsi 0x110
#define ExR12 0x118
#define ExR13 0x120
#define ExR14 0x128
#define ExR15 0x130
#define KEXCEPTION_FRAME_LENGTH 0x140
