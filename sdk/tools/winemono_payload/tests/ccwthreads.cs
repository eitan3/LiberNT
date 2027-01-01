/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Use COM wrappers of .NET objects from several threads (depends on timing, see ccwlock.c)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

class Program
{
    [DllImport("kernel32")] static extern int SetErrorMode(int mode);
    const int Threads = 4;
    static int failures, index;

    [ComVisible(true)] public class Item { public int Value = 7; }

    static void Parallel(Action<int> work)
    {
        var threads = new Thread[Threads];
        var start = new Barrier(Threads);
        for (int i = 0; i < Threads; i++) { int n = i; threads[i] = new Thread(() => { start.SignalAndWait(); work(n); }); threads[i].Start(); }
        foreach (Thread t in threads) t.Join();
    }

    static void Check(string name, bool ok) { index++; if (!ok) failures++; Console.WriteLine((ok ? "ok   " : "FAIL ") + name); Console.Out.Flush(); }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static IntPtr Exercise(int loops)
    {
        var item = new Item();
        IntPtr p = Marshal.GetIUnknownForObject(item);
        Marshal.Release(p);
        Parallel(n => { for (int i = 0; i < loops; i++) { Marshal.AddRef(p); Marshal.Release(p); } });
        Marshal.AddRef(p);
        GC.KeepAlive(item);
        return p;
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int Read(IntPtr p) { var item = Marshal.GetObjectForIUnknown(p) as Item; return item == null ? 0 : item.Value; }

    static int Main()
    {
        SetErrorMode(3);
        bool same = true;
        for (int round = 0; round < 300; round++)
        {
            var item = new Item();
            var found = new IntPtr[Threads];
            Parallel(n => found[n] = Marshal.GetIUnknownForObject(item));
            for (int i = 0; i < Threads; i++) { if (found[i] != found[0]) same = false; }
            for (int i = 0; i < Threads; i++) Marshal.Release(found[i]);
        }
        Check("all threads get the same pointer for one object", same);

        bool alive = true;
        for (int round = 0; round < 20; round++)
        {
            IntPtr p = Exercise(5000);
            for (int i = 0; i < 3; i++) { GC.Collect(); GC.WaitForPendingFinalizers(); }
            if (Read(p) != 7) alive = false;
            if (Marshal.Release(p) != 0) alive = false;
        }
        Check("a referenced object survives the garbage collector", alive);
        Console.WriteLine(index + " checks, " + failures + " failures");
        return failures;
    }
}
