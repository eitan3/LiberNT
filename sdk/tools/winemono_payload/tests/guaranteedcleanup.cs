/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test RuntimeHelpers.ExecuteCodeWithGuaranteedCleanup and NamedPipeServerStream.RunAsClient
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.IO.Pipes;
using System.Runtime.CompilerServices;
using System.Security.Principal;
using System.Threading;

static class Program
{
    static int failures;

    static void Check(string name, Func<bool> f)
    {
        bool ok = false;
        string error = "";
        try { ok = f(); } catch (Exception e) { error = " [" + e.GetType().Name + "]"; }
        if (!ok) failures++;
        Console.WriteLine((ok ? "ok   " : "FAIL ") + name + error);
    }

    static string Run(bool fail)
    {
        string log = "";
        object data = new object();
        var error = new ApplicationException();
        try
        {
            RuntimeHelpers.ExecuteCodeWithGuaranteedCleanup(
                o => { log += ReferenceEquals(o, data) ? "code " : "bad "; if (fail) throw error; },
                (o, thrown) => { log += (ReferenceEquals(o, data) ? "cleanup " : "bad ") + thrown + " "; }, data);
            log += "returned";
        }
        catch (ApplicationException e) { log += ReferenceEquals(e, error) ? "caught" : "other"; }
        return log;
    }

    static void AsClient(PipeStreamImpersonationWorker worker)
    {
        string name = "LiberNT-cleanup-" + Guid.NewGuid().ToString("N");
        using (var done = new ManualResetEvent(false))
        using (var server = new NamedPipeServerStream(name))
        {
            var thread = new Thread(() => {
                using (var c = new NamedPipeClientStream(".", name, PipeDirection.InOut, PipeOptions.None, TokenImpersonationLevel.Impersonation))
                {
                    c.Connect();
                    c.WriteByte(1);
                    done.WaitOne();
                }
            });
            thread.Start();
            try
            {
                server.WaitForConnection();
                server.ReadByte();
                server.RunAsClient(worker);
            }
            finally { done.Set(); thread.Join(); }
        }
    }

    static int Main()
    {
        string me = WindowsIdentity.GetCurrent().Name;
        Check("the code runs, then the cleanup", () => Run(false) == "code cleanup False returned");
        Check("the cleanup runs after an exception, which goes on", () => Run(true) == "code cleanup True caught");
        Check("RunAsClient runs as the client of the pipe", () => {
            WindowsIdentity client = null;
            AsClient(() => { client = WindowsIdentity.GetCurrent(true); });
            return client != null && client.Name == me;
        });
        Check("RunAsClient ends the impersonation", () => {
            bool ran = false;
            AsClient(() => { ran = true; });
            return ran && WindowsIdentity.GetCurrent(true) == null;
        });
        Check("RunAsClient ends the impersonation after an exception", () => {
            bool caught = false;
            try { AsClient(() => { throw new ApplicationException(); }); } catch (ApplicationException) { caught = true; }
            return caught && WindowsIdentity.GetCurrent(true) == null;
        });
        Console.WriteLine(failures + " failures");
        return failures;
    }
}
