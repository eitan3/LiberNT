/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The firmware restart policy (iwlrst.h) without hardware: the restarts admitted in a
 *              window, the exhaustion after them, the window that passes, and an assert a minute
 *              apart that never exhausts it
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define C_ASSERT(e) _Static_assert(e, #e)

#include "iwlrst.h"

/* the driver's bound, and the reference's own beside it (iwl-trans.c:126-198: the count cleared when
 * the last error lies 7 s back, the backoff of 60 s once the escalation is used up) */
C_ASSERT(IWL_FW_RESTART_MAX == 3 && IWL_FW_RESTART_WINDOW_MS == 60000);

static void TestWindow(void)
{
    IWL_RESTART_POLICY P = { 0, 0, 0 };

    /* the first assert opens the window and admits; the two next within it admit */
    assert(IwlRestartAdmit(&P, 1000) == 1 && P.Count == 1 && P.WindowStartMs == 1000 && !P.Exhausted);
    assert(IwlRestartAdmit(&P, 2000) == 1 && P.Count == 2 && P.WindowStartMs == 1000);
    assert(IwlRestartAdmit(&P, 30000) == 1 && P.Count == 3 && !P.Exhausted);
    /* the fourth within the window: refused, and for good whatever the clock does later */
    assert(IwlRestartAdmit(&P, 40000) == 0 && P.Exhausted && P.Count == 4);
    assert(IwlRestartAdmit(&P, 40001) == 0 && IwlRestartAdmit(&P, 1000000) == 0 && IwlRestartAdmit(&P, 999999999) == 0);
    assert(P.Exhausted && P.Count == 4);
    printf("window: three restarts admitted, the fourth refused and the policy exhausted for good\n");
}

static void TestWindowPasses(void)
{
    IWL_RESTART_POLICY P = { 0, 0, 0 };

    assert(IwlRestartAdmit(&P, 1000) == 1 && IwlRestartAdmit(&P, 2000) == 1 && P.Count == 2);
    /* the window's last millisecond is still the window */
    assert(IwlRestartAdmit(&P, 1000 + IWL_FW_RESTART_WINDOW_MS - 1) == 1 && P.Count == 3 && P.WindowStartMs == 1000);
    /* the window over: the count starts again with a new window, and nothing is exhausted */
    assert(IwlRestartAdmit(&P, 1000 + IWL_FW_RESTART_WINDOW_MS) == 1 && P.Count == 1 && P.WindowStartMs == 61000 && !P.Exhausted);
    assert(IwlRestartAdmit(&P, 62000) == 1 && IwlRestartAdmit(&P, 63000) == 1 && P.Count == 3);
    assert(IwlRestartAdmit(&P, 64000) == 0 && P.Exhausted);
    printf("window over: the count starts again at a new window, the fourth in that one refused\n");
}

static void TestAssertAMinuteApart(void)
{
    IWL_RESTART_POLICY P = { 0, 0, 0 };
    unsigned long i;

    /* an assert every window: each one admitted, the count one every time, never exhausted */
    for (i = 0; i < 10; i++)
        assert(IwlRestartAdmit(&P, 5000 + i * IWL_FW_RESTART_WINDOW_MS) == 1 && P.Count == 1 && !P.Exhausted);
    printf("a restart a minute: admitted every time\n");
}

static void TestFailedBoots(void)
{
    IWL_RESTART_POLICY P = { 0, 0, 0 };

    /* the driver's sequence (mlme.c IwlRestartFirmware): the assert admits a restart, a boot that
     * fails comes back to the policy for the next one, until the window's last: the assert, then
     * three failed boots, the third attempt being the window's third restart; the fourth refused */
    assert(IwlRestartAdmit(&P, 100000) == 1);
    assert(IwlRestartAdmit(&P, 105000) == 1 && IwlRestartAdmit(&P, 110000) == 1);
    assert(IwlRestartAdmit(&P, 115000) == 0 && P.Exhausted);
    printf("failed boots: the assert and two retries admitted, the next refused\n");
}

int main(void)
{
    TestWindow();
    TestWindowPasses();
    TestAssertAMinuteApart();
    TestFailedBoots();
    printf("iwlbe restart: 4 tests passed\n");
    return 0;
}
