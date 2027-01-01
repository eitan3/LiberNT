/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test Thread.DisableComObjectEagerCleanup in STA and MTA threads
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
using System;
using System.Threading;

static class Program
{
    static int failures;

    static void Check(string name, string got)
    {
        if (got != "none") failures++;
        Console.WriteLine((got == "none" ? "ok   " : "FAIL ") + name + ": " + got);
    }

    static string Call(Thread thread)
    {
        try { thread.DisableComObjectEagerCleanup(); return "none"; }
        catch (Exception e) { return e.GetType().Name; }
    }

    static int Main()
    {
        foreach (ApartmentState state in new[] { ApartmentState.STA, ApartmentState.MTA })
        {
            string inside = null;
            var thread = new Thread(() => { inside = Call(Thread.CurrentThread); });
            thread.SetApartmentState(state);
            Check(state + " thread before its start", Call(thread));
            thread.Start();
            thread.Join();
            Check(state + " thread from inside", inside);
        }
        Console.WriteLine("4 checks, {0} failures", failures);
        return failures;
    }
}
