/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The firmware restart policy after an assert: how many restarts the driver admits in a
 *              window, free of NDIS so the host test can walk the state machine without hardware
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

/*
 * Sources (LICENSING.md rule 7: the reference's behavior, re-stated; no code copied):
 *   iwl-trans.c:126-198       iwl_trans_determine_restart_mode: a restart count per device, cleared
 *                              when the last error lies IWL_TRANS_RESET_OK_TIME (7 s, :172-175) or
 *                              more back, an escalation of reset modes by the count, and the
 *                              BACKOFF mode once the count passes the list (:187-193), the next reset
 *                              delayed by IWL_TRANS_RESET_DELAY (60 s, :200), "Too many device errors
 *                              - delay next reset" (:237-241); :216-218 a work item scheduled before
 *                              the device was marked dead re-checks STATUS_TRANS_DEAD and returns
 *   mvm/mac80211.c:1130-1170  iwl_mvm_restart_cleanup: the device stopped, the AID, the scan state
 *                              and every interface cleaned, the PHY contexts and the key table reset
 *   mvm/mac80211.c:1225-1238  __iwl_mvm_mac_start under a restart: the status flags, the cleanup,
 *                              then iwl_mvm_up (mvm/fw.c:1737: start_hw, the firmware loaded, the
 *                              init commands); the interfaces are added again by mac80211
 * The driver's bound is its own: a fixed number of restarts per window, then none until the adapter
 * is reset (the reference backs off and continues with the heavier resets).
 */

/* the restarts admitted within the window; the window from the first of them */
#define IWL_FW_RESTART_MAX             3
#define IWL_FW_RESTART_WINDOW_MS       60000UL

typedef struct _IWL_RESTART_POLICY
{
    unsigned long Count;               /* the restarts admitted in the window */
    unsigned long long WindowStartMs;  /* when the window opened, the first restart's time */
    int Exhausted;                     /* the window saw IWL_FW_RESTART_MAX restarts and another
                                        * assert: no restart until the adapter is reset */
} IWL_RESTART_POLICY, *PIWL_RESTART_POLICY;

/*
 * Whether a firmware restart is admitted at NowMs (milliseconds since any fixed point that does not
 * wrap): the first assert of a window admits and opens it, so does every assert until the window has
 * seen IWL_FW_RESTART_MAX restarts; the next one within the window exhausts the policy for good.  An
 * assert after the window admits again, the count starting over.  NowMs before the window's start is
 * not a case: the clock only grows.
 */
static inline
int
IwlRestartAdmit(
    IWL_RESTART_POLICY *Policy,
    unsigned long long NowMs)
{
    if (Policy->Exhausted)
        return 0;
    if (Policy->Count && NowMs - Policy->WindowStartMs >= IWL_FW_RESTART_WINDOW_MS)
        Policy->Count = 0;
    if (!Policy->Count)
        Policy->WindowStartMs = NowMs;
    Policy->Count++;
    if (Policy->Count > IWL_FW_RESTART_MAX)
    {
        Policy->Exhausted = 1;
        return 0;
    }
    return 1;
}
