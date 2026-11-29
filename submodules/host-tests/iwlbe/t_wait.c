/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The armed-notification wait of the BE200 miniport: a delivered notification wins
 *              over a firmware error that follows it in the same worker pass, an error alone is
 *              the error, the time alone is the timeout, and a re-arm forgets the old delivery
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "iwlwait.h"

/* The waiter before the fix: woken, the firmware-error flag decided the outcome, so a
 * notification delivered and then an error in the same worker pass was reported as "no ALIVE". */
static unsigned int OldOutcome(int Woken, int Dead)
{
    if (!Woken)
        return IWL_WAIT_TIMEOUT;
    return Dead ? IWL_WAIT_HW_ERROR : IWL_WAIT_SUCCESS;
}

static void TestDeliveredThenError(void)
{
    IWL_WAIT Wait = {0, 0};

    IwlWaitArm(&Wait);
    /* the worker's pass: the dispatch copies the notification and signals, the error path follows */
    assert(IwlWaitDeliver(&Wait) == 1);
    assert(Wait.Armed == 0 && Wait.Delivered == 1);
    /* the waiter runs after both: SUCCESS with the payload, the error is left for the next wait */
    assert(IwlWaitOutcome(&Wait, 1, 1) == IWL_WAIT_SUCCESS);
    /* the same when the signal raced the end of the time */
    assert(IwlWaitOutcome(&Wait, 0, 1) == IWL_WAIT_SUCCESS);
    /* the old waiter reported this order as the error */
    assert(OldOutcome(1, 1) == IWL_WAIT_HW_ERROR);
}

static void TestErrorOnly(void)
{
    IWL_WAIT Wait = {0, 0};

    IwlWaitArm(&Wait);
    /* the error path signals the waiter: nothing was delivered, the flag is set */
    assert(IwlWaitOutcome(&Wait, 1, 1) == IWL_WAIT_HW_ERROR);
    assert(OldOutcome(1, 1) == IWL_WAIT_HW_ERROR);
    /* still armed: a late notification of the wanted id would still be delivered */
    assert(Wait.Armed == 1 && Wait.Delivered == 0);
    assert(IwlWaitDeliver(&Wait) == 1);
    assert(IwlWaitOutcome(&Wait, 1, 1) == IWL_WAIT_SUCCESS);
}

static void TestTimeout(void)
{
    IWL_WAIT Wait = {0, 0};

    IwlWaitArm(&Wait);
    assert(IwlWaitOutcome(&Wait, 0, 0) == IWL_WAIT_TIMEOUT);
    assert(OldOutcome(0, 0) == IWL_WAIT_TIMEOUT);
    /* the time ran out after the error path signalled: the error is the answer, not the timeout */
    assert(IwlWaitOutcome(&Wait, 0, 1) == IWL_WAIT_HW_ERROR);
}

static void TestSignalledWithoutDelivery(void)
{
    IWL_WAIT Wait = {0, 0};

    /* signalled, nothing delivered, no error: the outcome the waiter always returned */
    IwlWaitArm(&Wait);
    assert(IwlWaitOutcome(&Wait, 1, 0) == IWL_WAIT_SUCCESS);
    assert(OldOutcome(1, 0) == IWL_WAIT_SUCCESS);
}

static void TestRearmForgetsDelivery(void)
{
    IWL_WAIT Wait = {0, 0};

    IwlWaitArm(&Wait);
    assert(IwlWaitDeliver(&Wait) == 1);
    assert(IwlWaitOutcome(&Wait, 1, 1) == IWL_WAIT_SUCCESS);
    /* the next wait must not inherit the delivery */
    IwlWaitArm(&Wait);
    assert(Wait.Armed == 1 && Wait.Delivered == 0);
    assert(IwlWaitOutcome(&Wait, 1, 1) == IWL_WAIT_HW_ERROR);
    assert(IwlWaitOutcome(&Wait, 0, 0) == IWL_WAIT_TIMEOUT);
}

static void TestNotArmed(void)
{
    IWL_WAIT Wait = {0, 0};

    /* a packet of the wanted id while nothing waits: not taken, nothing recorded */
    assert(IwlWaitDeliver(&Wait) == 0);
    assert(Wait.Armed == 0 && Wait.Delivered == 0);
    IwlWaitArm(&Wait);
    assert(IwlWaitDeliver(&Wait) == 1);
    /* a second packet before the re-arm: not taken either */
    assert(IwlWaitDeliver(&Wait) == 0);
    assert(Wait.Delivered == 1);
}

int main(void)
{
    TestDeliveredThenError();
    TestErrorOnly();
    TestTimeout();
    TestSignalledWithoutDelivery();
    TestRearmForgetsDelivery();
    TestNotArmed();
    printf("iwlbe.wait: ok\n");
    return 0;
}
