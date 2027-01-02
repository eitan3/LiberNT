/*
 * PROJECT:     LiberNT kernel-mode tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Messages between the parts of the test of a user APC that is pending when a user-mode callback starts
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#define IOCTL_USER_CALLBACK_APC 1

#define CALLBACK_ARGUMENT 0x11223344
#define CALLBACK_ANSWER   0x55667788
#define CALLBACK_STATUS   ((LONG)0x40001234)

typedef struct _USER_CALLBACK_APC
{
    PVOID ApcRoutine;
    PVOID Context;
    LONG WaitStatus;
    LONG CallbackStatus;
    LONG ContextStatus;
    ULONG KernelRoutineCalls;
    ULONG AnswerLength;
    ULONG Answer;
} USER_CALLBACK_APC, *PUSER_CALLBACK_APC;
