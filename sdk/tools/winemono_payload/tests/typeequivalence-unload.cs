/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Run the type equivalence test in application domains that are unloaded
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;

static class Unload
{
    static int Main(string[] args)
    {
        string test = args.Length > 0 ? args[0] : "typeequivalence-user.exe";
        int failures = 0;
        for (int i = 0; i < 6; i++)
        {
            var setup = new AppDomainSetup { ApplicationBase = AppDomain.CurrentDomain.BaseDirectory };
            AppDomain domain = AppDomain.CreateDomain("round " + i, null, setup);
            int result = domain.ExecuteAssembly(System.IO.Path.Combine(setup.ApplicationBase, test));
            AppDomain.Unload(domain);
            GC.Collect();
            GC.WaitForPendingFinalizers();
            if (result != 0) { failures++; Console.WriteLine("FAIL round " + i + ": " + result + " failures"); }
        }
        Console.WriteLine("unload {0}: 6 checks, {1} failures", IntPtr.Size * 8, failures);
        return failures;
    }
}
