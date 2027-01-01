/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests that a COM object has one .NET wrapper as long as the wrapper is in use
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;

[ComImport, Guid("0f2a7c55-6a1b-4c1e-9a52-3d6c1f0e7b21"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface INative
{
    void Method();
}

/* A COM object that counts its references and can interrupt its caller */
class Native
{
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int QueryFn(IntPtr self, ref Guid iid, out IntPtr result);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int CountFn(IntPtr self);

    static readonly Guid Unknown = new Guid("00000000-0000-0000-c000-000000000046");
    static readonly List<Native> all = new List<Native>(); /* a late finalizer can still call any of them */
    readonly Delegate[] methods;
    public readonly IntPtr Pointer;
    public int References = 1;
    public Action OnCall;
    public int CallsBefore;

    public Native()
    {
        lock (all) all.Add(this);
        methods = new Delegate[]
        {
            new QueryFn((IntPtr self, ref Guid iid, out IntPtr result) =>
            {
                result = iid == Unknown || iid == typeof(INative).GUID ? self : IntPtr.Zero;
                if (result == IntPtr.Zero)
                    return unchecked((int)0x80004002);
                Interlocked.Increment(ref References);
                Interrupt();
                return 0;
            }),
            new CountFn(self =>
            {
                int count = Interlocked.Increment(ref References);
                Interrupt();
                return count;
            }),
            new CountFn(self =>
            {
                int count = Interlocked.Decrement(ref References);
                Interrupt();
                return count;
            }),
        };
        IntPtr table = Marshal.AllocHGlobal(4 * IntPtr.Size);
        Pointer = table;
        Marshal.WriteIntPtr(table, table + IntPtr.Size);
        for (int i = 0; i < methods.Length; i++)
            Marshal.WriteIntPtr(table, (i + 1) * IntPtr.Size, Marshal.GetFunctionPointerForDelegate(methods[i]));
    }

    void Interrupt()
    {
        if (OnCall == null || CallsBefore-- != 0)
            return;
        Action action = OnCall;
        OnCall = null;
        action();
    }
}

/* Keeps the finalizer thread busy until it is told to go on */
class Blocker
{
    public static readonly ManualResetEvent Entered = new ManualResetEvent(false), Leave = new ManualResetEvent(false);
    ~Blocker() { Entered.Set(); Leave.WaitOne(); }
}

static class Program
{
    static int checks, failures;

    static void Check(string name, bool ok)
    {
        checks++;
        if (!ok) failures++;
        Console.WriteLine((ok ? "ok   " : "FAIL ") + name);
    }

    /* The stack of a thread that ended cannot keep an object alive */
    static void OnThread(ThreadStart f)
    {
        var thread = new Thread(f);
        thread.Start();
        thread.Join();
    }

    static void TestLateFinalizer()
    {
        var native = new Native();
        WeakReference old = null;

        OnThread(() => new Blocker());
        GC.Collect();
        Blocker.Entered.WaitOne();
        OnThread(() => old = new WeakReference((INative)Marshal.GetObjectForIUnknown(native.Pointer)));
        GC.Collect();
        Check("the first wrapper is gone", !old.IsAlive);
        int references = native.References;
        object wrapper = (INative)Marshal.GetObjectForIUnknown(native.Pointer);
        Blocker.Leave.Set();
        GC.WaitForPendingFinalizers();
        Check("its finalizer ran after the new wrapper was made", references > 1);
        Check("the new wrapper is found after that", ReferenceEquals(wrapper, Marshal.GetObjectForIUnknown(native.Pointer)));
        GC.KeepAlive(wrapper);
    }

    static void TestTwoThreads()
    {
        int places = 0;
        bool interrupted = true, same = true, found = true;

        /* The second thread comes in at each call that the first one makes */
        for (int i = 0; interrupted; i++)
        {
            var native = new Native { CallsBefore = i };
            object first, second = null;

            native.OnCall = () => OnThread(() => second = Marshal.GetObjectForIUnknown(native.Pointer));
            first = Marshal.GetObjectForIUnknown(native.Pointer);
            interrupted = native.OnCall == null;
            native.OnCall = null;
            if (!interrupted)
                break;
            places++;
            same &= ReferenceEquals(first, second);
            found &= ReferenceEquals(first, Marshal.GetObjectForIUnknown(native.Pointer));
        }
        Console.WriteLine("     the second thread came in at {0} places", places);
        Check("two threads get the same wrapper", same);
        Check("the next call gets it too", found);
    }

    static void TestRelease()
    {
        var native = new Native();
        object wrapper = Marshal.GetObjectForIUnknown(native.Pointer);

        Check("a second use counts", ReferenceEquals(wrapper, Marshal.GetObjectForIUnknown(native.Pointer)) && Marshal.ReleaseComObject(wrapper) == 1);
        Check("the last release lets the object go", Marshal.ReleaseComObject(wrapper) == 0 && native.References == 1);
        object other = Marshal.GetObjectForIUnknown(native.Pointer);
        Check("a new use makes a new wrapper", !ReferenceEquals(wrapper, other));
        Check("the released wrapper stays released", Marshal.ReleaseComObject(wrapper) == -1);
        Check("the new wrapper is still found", ReferenceEquals(other, Marshal.GetObjectForIUnknown(native.Pointer)));
    }

    [MTAThread]
    static int Main()
    {
        TestRelease();
        TestTwoThreads();
        TestLateFinalizer();
        Console.WriteLine("{0} checks, {1} failures", checks, failures);
        return failures;
    }
}
