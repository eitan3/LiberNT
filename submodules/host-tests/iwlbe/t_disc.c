/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The held OID_DOT11_DISCONNECT_REQUEST of the BE200 miniport: held while
 *              associated, completed by the disassociation indication, by the watchdog
 *              when none comes, superseded without loss, refused when not associated
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "iwldisc.h"

static int Request1, Request2;

static void TestNotAssociated(void)
{
    IWL_DISC Disc = {0, 0, 0};
    void *Request = &Request1;

    /* nwifi reads this as "the station has no link" and follows with a reset */
    assert(IwlDiscStart(&Disc, &Request2, 0, 100, &Request) == IWL_DISC_INVALID_STATE);
    assert(Request == NULL);
    assert(Disc.Pending == 0 && Disc.Request == NULL);
    /* nothing was held: nothing is ever completed for it */
    assert(IwlDiscIndicated(&Disc, &Request) == 0 && Request == NULL);
    assert(IwlDiscTick(&Disc, 100 + 1000000, 10, &Request) == 0 && Request == NULL);
    assert(IwlDiscCancel(&Disc, &Request) == 0 && Request == NULL);
}

static void TestCompletedByIndication(void)
{
    IWL_DISC Disc = {0, 0, 0};
    void *Request = NULL;

    assert(IwlDiscStart(&Disc, &Request1, 1, 1000, &Request) == IWL_DISC_PENDING);
    assert(Request == NULL);
    assert(Disc.Pending == 1 && Disc.Request == &Request1 && Disc.Queued == 1000);

    /* the watchdog has nothing to say while the request is young */
    assert(IwlDiscTick(&Disc, 1000 + 1999, 2000, &Request) == 0 && Request == NULL);

    /* NDIS_STATUS_DOT11_DISASSOCIATION raised: the very request completes, once */
    assert(IwlDiscIndicated(&Disc, &Request) == 1 && Request == &Request1);
    assert(Disc.Pending == 0 && Disc.Request == NULL);
    assert(IwlDiscIndicated(&Disc, &Request) == 0 && Request == NULL);
    /* and the watchdog that fires later finds nothing to complete twice */
    assert(IwlDiscTick(&Disc, 1000 + 100000, 2000, &Request) == 0 && Request == NULL);
}

static void TestWatchdog(void)
{
    IWL_DISC Disc = {0, 0, 0};
    void *Request = NULL;

    assert(IwlDiscStart(&Disc, &Request1, 1, 5000, &Request) == IWL_DISC_PENDING && Request == NULL);
    /* one tick short of the timeout: still held */
    assert(IwlDiscTick(&Disc, 5000 + 2000 - 1, 2000, &Request) == 0 && Request == NULL);
    assert(Disc.Pending == 1 && Disc.Request == &Request1);
    /* the timeout: completed with the failure, and never completed again */
    assert(IwlDiscTick(&Disc, 5000 + 2000, 2000, &Request) == 1 && Request == &Request1);
    assert(Disc.Pending == 0 && Disc.Request == NULL);
    assert(IwlDiscIndicated(&Disc, &Request) == 0 && Request == NULL);
    assert(IwlDiscTick(&Disc, 5000 + 99999, 2000, &Request) == 0 && Request == NULL);
}

static void TestSuperseded(void)
{
    IWL_DISC Disc = {0, 0, 0};
    void *Request = NULL;

    assert(IwlDiscStart(&Disc, &Request1, 1, 10, &Request) == IWL_DISC_PENDING && Request == NULL);
    /* a second request while the first is held: the first comes back for a FAILURE
     * completion, so no request is ever dropped silently */
    assert(IwlDiscStart(&Disc, &Request2, 1, 20, &Request) == IWL_DISC_PENDING);
    assert(Request == &Request1);
    assert(Disc.Pending == 1 && Disc.Request == &Request2 && Disc.Queued == 20);
    /* the indication completes the current one, and the watchdog clocks from its own time */
    assert(IwlDiscTick(&Disc, 10 + 2000, 2000, &Request) == 0 && Request == NULL);
    assert(IwlDiscIndicated(&Disc, &Request) == 1 && Request == &Request2);
    assert(Disc.Pending == 0);
}

static void TestCancelAndValues(void)
{
    IWL_DISC Disc = {0, 0, 0};
    void *Request = NULL;

    assert(IwlDiscStart(&Disc, &Request1, 1, 1, &Request) == IWL_DISC_PENDING && Request == NULL);
    /* halt: whatever is held completes with the failure */
    assert(IwlDiscCancel(&Disc, &Request) == 1 && Request == &Request1);
    assert(IwlDiscCancel(&Disc, &Request) == 0 && Request == NULL);

    /* the NDIS values the driver completes with (ntstatus.h): SUCCESS, PENDING 0x103,
     * FAILURE 0xC0000001, INVALID_STATE = STATUS_INVALID_DEVICE_STATE 0xC0000184 */
    assert(IWL_DISC_SUCCESS == 0x00000000u);
    assert(IWL_DISC_PENDING == 0x00000103u);
    assert(IWL_DISC_FAILURE == 0xC0000001u);
    assert(IWL_DISC_INVALID_STATE == 0xC0000184u);
}

int main(void)
{
    TestNotAssociated();
    TestCompletedByIndication();
    TestWatchdog();
    TestSuperseded();
    TestCancelAndValues();
    printf("iwlbe.disc: 5 cases passed\n");
    return 0;
}
