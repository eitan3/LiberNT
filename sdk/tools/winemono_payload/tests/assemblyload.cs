/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test that an AssemblyLoad handler can wait for another thread that loads a class
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.CompilerServices;
using System.Threading;

class Derived : LibraryBase
{
    public override int Value() { return base.Value() + 1; }
}

class OnlyUsedByWorker
{
    public readonly int Number = 5;
}

static class Program
{
    /* Only a failing run waits this long: the worker is then blocked for good */
    const int Blocked = 20000;

    static readonly ManualResetEvent start = new ManualResetEvent(false), finished = new ManualResetEvent(false);
    static int failures, events, handlerThread;
    static bool workerFinished, usedBeforeEvent, used;

    static void Check(string name, bool ok)
    {
        if (!ok) failures++;
        Console.WriteLine((ok ? "ok   " : "FAIL ") + name);
        Console.Out.Flush();
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int UseInWorker() { return new OnlyUsedByWorker().Number; }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int UseDerived()
    {
        used = true;
        return new Derived().Value();
    }

    static void Worker()
    {
        start.WaitOne();
        UseInWorker();
        finished.Set();
    }

    static void OnLoad(object sender, AssemblyLoadEventArgs args)
    {
        if (args.LoadedAssembly.GetName().Name != "assemblyload-library") return;
        events++;
        handlerThread = Thread.CurrentThread.ManagedThreadId;
        usedBeforeEvent = used;
        start.Set();
        workerFinished = finished.WaitOne(Blocked);
    }

    static int Main()
    {
        Thread worker = new Thread(Worker);
        worker.IsBackground = true;
        worker.Start();
        AppDomain.CurrentDomain.AssemblyLoad += OnLoad;
        int value = UseDerived();

        Check("the class works", value == 2);
        Check("one event for the library", events == 1);
        Check("the event comes on the loading thread", handlerThread == Thread.CurrentThread.ManagedThreadId);
        Check("the event comes before the class is used", events == 1 && !usedBeforeEvent);
        Check("another thread can load a class during the event", workerFinished);
        Console.WriteLine("5 checks, " + failures + " failures");
        return failures;
    }
}
