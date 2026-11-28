/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The kernel types and annotations the iwlbe firmware parser includes; enough
 *              of ntddk.h for the parser to compile on the host
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

typedef int8_t CHAR;
typedef uint8_t UCHAR, *PUCHAR;
typedef uint16_t USHORT;
typedef uint32_t ULONG;
typedef uint64_t ULONGLONG;
typedef int32_t LONG;
typedef int32_t NTSTATUS;
typedef UCHAR BOOLEAN;
typedef void VOID, *PVOID;

#define STATUS_SUCCESS                  ((NTSTATUS)0)
#define STATUS_INVALID_IMAGE_FORMAT    ((NTSTATUS)0xC000007BL)

#define TRUE                            1
#define FALSE                           0

#define RTL_NUMBER_OF(a)                (sizeof(a) / sizeof((a)[0]))

#define _In_
#define _Inout_
#define _In_reads_(n)
#define _In_reads_bytes_(n)
#define _Out_
#define _Out_writes_(n)
