/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The network flyout shows a change that arrives while it reads the networks
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define WIN32_LEAN_AND_MEAN
#include <windef.h>
#include <winbase.h>
#include <hostcheck.h>
#undef ASSERT
#define ASSERT(x) HOST_CHECK(x)

/* Lets the worker finish between two steps of a request */
static ULONG FinishBefore;
static LONG StepCompareExchange(volatile LONG *Target, LONG New, LONG Old);
static LONG (*CompareExchange)(volatile LONG *, LONG, LONG) = StepCompareExchange;

#undef InterlockedCompareExchange
#define InterlockedCompareExchange(Target, New, Old) CompareExchange(Target, New, Old)
#include "base/shell/explorer/netrefresh.h"

static LONG StepCompareExchange(volatile LONG *Target, LONG New, LONG Old)
{
    if (FinishBefore && --FinishBefore == 0)
        HOST_CHECK(!NetRefreshFinish(Target));
    return __sync_val_compare_and_swap(Target, Old, New);
}

static volatile LONG State;
static ULONG Network, Shown, Reads;

/* One pass of the worker; the network changes after it was read and before the worker finishes */
static BOOL Pass(ULONG Changes)
{
    ULONG Read = Network;
    BOOL Again;

    Reads++;
    while (Changes--)
    {
        Network++;
        HOST_CHECK(!NetRefreshRequest(&State, FALSE));
    }
    Again = NetRefreshFinish(&State);
    Shown = Read;
    return Again;
}

static void Run(ULONG Changes)
{
    Reads = 0;
    HOST_CHECK(NetRefreshRequest(&State, FALSE));
    while (Pass(Changes) && Reads < 10)
        Changes = 0;
    HOST_CHECK_MSG(Shown == Network, "the flyout shows an old state of the network");
    HOST_CHECK(State == NetRefreshIdle);
}

int main(void)
{
    Run(0);
    HOST_CHECK(Reads == 1);
    Run(1);
    HOST_CHECK(Reads == 2);
    Run(5);
    HOST_CHECK_MSG(Reads == 2, "changes during one pass need one more pass");

    HOST_CHECK(NetRefreshRequest(&State, TRUE));
    HOST_CHECK(!NetRefreshRequest(&State, TRUE));
    HOST_CHECK_MSG(!NetRefreshFinish(&State), "the caller repeats a refused scan itself");
    HOST_CHECK(State == NetRefreshIdle);

    HOST_CHECK(NetRefreshRequest(&State, FALSE));
    FinishBefore = 2;
    HOST_CHECK_MSG(NetRefreshRequest(&State, FALSE), "a worker that just finished cannot take the request");
    HOST_CHECK(State == NetRefreshRunning && !NetRefreshFinish(&State));
    return HOST_CHECK_DONE();
}
