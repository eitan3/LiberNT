/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Call COM wrappers whose object was collected already
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

[ComVisible(true), Guid("6c8c5a41-3d9a-4d0e-9a5d-5f0a1a1c2e01"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface INumber { int Get(); }

[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Number : INumber { public static int Calls; public int Get() { Calls++; return 7; } }

[ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)]
public class Dispatched { public static int Calls; public int Get() { Calls++; return 7; } }

class Gate
{
    public static readonly ManualResetEvent Inside = new ManualResetEvent(false), Open = new ManualResetEvent(false);
    ~Gate() { Inside.Set(); Open.WaitOne(); }
}

static class Program
{
    const int Count = 200, Failed = unchecked((int)0x80004003);
    delegate int QueryInterface(IntPtr self, ref Guid iid, out IntPtr result);
    delegate int Get(IntPtr self, out int value);
    [StructLayout(LayoutKind.Sequential)] struct Parameters { public IntPtr Args, Names; public int ArgCount, NameCount; }
    delegate int Invoke(IntPtr self, int id, ref Guid iid, int lcid, short flags, ref Parameters parameters, IntPtr result, IntPtr exception, IntPtr argument);

    static int failures, checks;
    static readonly IntPtr[] numbers = new IntPtr[Count], dispatched = new IntPtr[Count];
    static readonly WeakReference[] numberObjects = new WeakReference[Count], dispatchedObjects = new WeakReference[Count];

    static void Check(string name, bool ok) { checks++; if (!ok) failures++; Console.WriteLine((ok ? "ok   " : "FAIL ") + name); Console.Out.Flush(); }

    static T Method<T>(IntPtr self, int slot) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(self), slot * IntPtr.Size), typeof(T)); }

    [MethodImpl(MethodImplOptions.NoInlining)] static void MakeGate() { new Gate(); }

    static void OnThread(ThreadStart work) { Thread t = new Thread(work); t.Start(); t.Join(); }

    static void MakeObjects()
    {
        for (int i = 0; i < Count; i++)
        {
            Number n = new Number(); Dispatched d = new Dispatched();
            numbers[i] = Marshal.GetComInterfaceForObject(n, typeof(INumber)); dispatched[i] = Marshal.GetIDispatchForObject(d);
            numberObjects[i] = new WeakReference(n); dispatchedObjects[i] = new WeakReference(d);
            Marshal.Release(numbers[i]); Marshal.Release(dispatched[i]);
        }
    }

    static int Find(WeakReference[] objects) { for (int i = 0; i < Count; i++) if (!objects[i].IsAlive) return i; return -1; }

    static int Main()
    {
        for (int i = 0; i < 20 && !Gate.Inside.WaitOne(0); i++) { for (int j = 0; j < 20; j++) OnThread(MakeGate); GC.Collect(); }
        Gate.Inside.WaitOne();
        OnThread(MakeObjects);
        GC.Collect();

        int number = Find(numberObjects), disp = Find(dispatchedObjects);
        Check("objects were collected while the finalizers wait", number >= 0 && disp >= 0);
        if (failures == 0)
        {
            Guid iid = new Guid("00000000-0000-0000-c000-000000000046"), none = Guid.Empty;
            IntPtr result = new IntPtr(1); int value; Parameters parameters = new Parameters();
            int hr = Method<Get>(numbers[number], 3)(numbers[number], out value);
            Check("method reports the collected object", hr == Failed && Number.Calls == 0);
            hr = Method<QueryInterface>(numbers[number], 0)(numbers[number], ref iid, out result);
            Check("QueryInterface reports the collected object", hr == Failed && result == IntPtr.Zero);
            int id = Id(disp);
            hr = Method<Invoke>(dispatched[disp], 6)(dispatched[disp], id, ref none, 0, 1, ref parameters, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
            Check("IDispatch::Invoke reports the collected object", hr == Failed && Dispatched.Calls == 0);
            Check("AddRef and Release still count", Marshal.AddRef(numbers[number]) == 1 && Marshal.Release(numbers[number]) == 0);
        }
        Gate.Open.Set();
        Console.WriteLine("{0} checks, {1} failures", checks, failures);
        return failures;
    }

    delegate int GetIds(IntPtr self, ref Guid iid, IntPtr[] names, int count, int lcid, int[] ids);
    static int Id(int index)
    {
        Guid none = Guid.Empty; IntPtr name = Marshal.StringToCoTaskMemUni("Get"); int[] ids = new int[1];
        int hr = Method<GetIds>(dispatched[index], 5)(dispatched[index], ref none, new IntPtr[] { name }, 1, 0, ids);
        Marshal.FreeCoTaskMem(name);
        Check("IDispatch::GetIDsOfNames needs no object", hr == 0);
        return ids[0];
    }
}
