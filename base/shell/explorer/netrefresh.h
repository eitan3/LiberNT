/*
 * PROJECT:     LiberNT Explorer
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Decides when the worker of the network flyout reads the networks again
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

typedef enum _NET_REFRESH_STATE
{
    NetRefreshIdle = 0,
    NetRefreshRunning = 1,
    NetRefreshAgain = 2
} NET_REFRESH_STATE;

/* TRUE: the caller starts the worker. A busy worker takes a plain request as one more pass; a scan is for the caller to repeat. */
static inline BOOL
NetRefreshRequest(volatile LONG *State, BOOL Scan)
{
    LONG Old;

    do
    {
        Old = InterlockedCompareExchange(State, NetRefreshRunning, NetRefreshIdle);
        ASSERT(Old >= NetRefreshIdle && Old <= NetRefreshAgain);
        if (Old == NetRefreshIdle)
            return TRUE;
        if (Scan || Old == NetRefreshAgain)
            return FALSE;
        Old = InterlockedCompareExchange(State, NetRefreshAgain, NetRefreshRunning);
    } while (Old == NetRefreshIdle);

    return FALSE;
}

/* TRUE: the worker reads the networks once more */
static inline BOOL
NetRefreshFinish(volatile LONG *State)
{
    LONG Old = InterlockedCompareExchange(State, NetRefreshIdle, NetRefreshRunning);

    ASSERT(Old == NetRefreshRunning || Old == NetRefreshAgain);
    if (Old == NetRefreshRunning)
        return FALSE;
    Old = InterlockedExchange(State, NetRefreshRunning);
    ASSERT(Old == NetRefreshAgain);
    return TRUE;
}
