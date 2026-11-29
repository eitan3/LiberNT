/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The armed-notification wait, free of the kernel so the host tests can run it: the
 *              dispatcher's delivery and the waiter's outcome for every order of delivery, firmware
 *              error and timeout.  Only plain C types.
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

/* The status values the waiter returns; trans.c pins them to the NTSTATUS macros. */
#define IWL_WAIT_SUCCESS        0x00000000u
#define IWL_WAIT_TIMEOUT        0xC00000B5u   /* STATUS_IO_TIMEOUT */
#define IWL_WAIT_HW_ERROR       0xC0000483u   /* STATUS_DEVICE_HARDWARE_ERROR */

typedef struct _IWL_WAIT
{
    volatile long Armed;       /* a notification of the wanted id is expected */
    volatile long Delivered;   /* the dispatcher copied one since the arm */
} IWL_WAIT;

/* Arm for the next notification: whatever was delivered before is forgotten. */
static inline
void
IwlWaitArm(
    IWL_WAIT *Wait)
{
    Wait->Delivered = 0;
    Wait->Armed = 1;
}

/* The dispatcher holds a packet of the wanted id.  Returns 1 when one was armed (the waiter is
 * told), 0 when nothing waits for it. */
static inline
int
IwlWaitDeliver(
    IWL_WAIT *Wait)
{
    if (!Wait->Armed)
        return 0;
    Wait->Armed = 0;
    Wait->Delivered = 1;
    return 1;
}

/* The waiter, back from its wait: Woken is 1 when the event was signalled, 0 when the time ran
 * out; Dead is the firmware-error flag as it reads now.  A delivered notification wins over an
 * error that followed it in the same worker pass (the dispatcher signals, the error path signals
 * again): the waiter returns SUCCESS with the payload and the error surfaces at the next wait or
 * command.  An error that came alone is the error, even when its signal landed after the time ran
 * out; only the time alone is the timeout. */
static inline
unsigned int
IwlWaitOutcome(
    const IWL_WAIT *Wait,
    int Woken,
    int Dead)
{
    if (Wait->Delivered)
        return IWL_WAIT_SUCCESS;
    if (Dead)
        return IWL_WAIT_HW_ERROR;
    if (!Woken)
        return IWL_WAIT_TIMEOUT;
    return IWL_WAIT_SUCCESS;
}
