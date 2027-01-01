/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test Marshal.CreateAggregatedObject
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;

[ComVisible(true), Guid("6a1f0c52-8c1e-4d1a-9a0e-51b0c6c1d701"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IInner
{
    [PreserveSig] int Value();
}

[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Inner : IInner
{
    public int Value() { return 42; }
}

[UnmanagedFunctionPointer(CallingConvention.StdCall)]
delegate int QueryInterfaceFn(IntPtr self, ref Guid iid, out IntPtr result);
[UnmanagedFunctionPointer(CallingConvention.StdCall)]
delegate int CountFn(IntPtr self);

class Outer
{
    public static readonly Guid Unknown = new Guid("00000000-0000-0000-c000-000000000046");
    public static readonly Guid Private = new Guid("6a1f0c52-8c1e-4d1a-9a0e-51b0c6c1d702");
    public readonly IntPtr Pointer = Marshal.AllocCoTaskMem(4 * IntPtr.Size);
    public IntPtr Inner;
    public int References = 1, Queries;
    readonly Delegate[] methods;

    public Outer()
    {
        methods = new Delegate[] { new QueryInterfaceFn(QueryInterface), new CountFn(p => ++References), new CountFn(p => --References) };
        Marshal.WriteIntPtr(Pointer, IntPtr.Add(Pointer, IntPtr.Size));
        for (int i = 0; i < 3; i++)
            Marshal.WriteIntPtr(Pointer, (i + 1) * IntPtr.Size, Marshal.GetFunctionPointerForDelegate(methods[i]));
    }

    int QueryInterface(IntPtr self, ref Guid iid, out IntPtr result)
    {
        Queries++;
        result = IntPtr.Zero;
        if (iid == Unknown || iid == Private)
        {
            result = Pointer;
            References++;
            return 0;
        }
        return Inner == IntPtr.Zero ? unchecked((int)0x80004002) : Marshal.QueryInterface(Inner, ref iid, out result);
    }
}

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

    static bool Refused(string parameter, Action f)
    {
        try { f(); } catch (ArgumentException e) { return e.ParamName == parameter; }
        return false;
    }

    static IntPtr Query(IntPtr p, Guid iid)
    {
        IntPtr result;
        return Marshal.QueryInterface(p, ref iid, out result) == 0 ? result : IntPtr.Zero;
    }

    static Outer Create(Inner o)
    {
        var outer = new Outer();
        outer.Inner = Marshal.CreateAggregatedObject(outer.Pointer, o);
        return outer;
    }

    static int Call(IntPtr p)
    {
        IntPtr method = Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), 3 * IntPtr.Size);
        return ((CountFn)Marshal.GetDelegateForFunctionPointer(method, typeof(CountFn)))(p);
    }

    static int Main()
    {
        Guid iid = typeof(IInner).GUID;
        Check("the inner object is not the outer", () => {
            var outer = Create(new Inner());
            return outer.Inner != IntPtr.Zero && outer.Inner != outer.Pointer && outer.References == 1;
        });
        Check("generic version", () => Marshal.CreateAggregatedObject<Inner>(new Outer().Pointer, new Inner()) != IntPtr.Zero);
        Check("the inner IUnknown is its own", () => {
            var outer = Create(new Inner());
            return Query(outer.Inner, Outer.Unknown) == outer.Inner && outer.References == 1;
        });
        Check("an interface can be called", () => Call(Query(Create(new Inner()).Inner, iid)) == 42);
        Check("an interface counts on the outer", () => {
            var outer = Create(new Inner());
            IntPtr p = Query(outer.Inner, iid);
            bool ok = outer.References == 2;
            Marshal.AddRef(p);
            ok &= outer.References == 3;
            Marshal.Release(p);
            Marshal.Release(p);
            return ok && outer.References == 1;
        });
        Check("the IUnknown of an interface is the outer", () => {
            var outer = Create(new Inner());
            return Query(Query(outer.Inner, iid), Outer.Unknown) == outer.Pointer;
        });
        Check("an interface finds the interfaces of the outer", () => {
            var outer = Create(new Inner());
            return Query(Query(outer.Inner, iid), Outer.Private) == outer.Pointer;
        });
        Check("the object has the IUnknown of the outer", () => {
            var o = new Inner();
            var outer = Create(o);
            IntPtr p = Marshal.GetIUnknownForObject(o);
            return p == outer.Pointer && outer.References == 2;
        });
        Check("the inner keeps the object alive until its release", () => {
            WeakReference weak;
            IntPtr inner = Collectable(out weak);
            GC.Collect();
            GC.WaitForPendingFinalizers();
            return weak.Target != null && Marshal.AddRef(inner) == 2 && Marshal.Release(inner) == 1 && Marshal.Release(inner) == 0;
        });
        Check("an object with an interface pointer is refused", () => {
            var o = new Inner();
            Marshal.GetComInterfaceForObject(o, typeof(IInner));
            return Refused("o", () => Create(o));
        });
        Check("also after the pointer was released", () => {
            var o = new Inner();
            return Marshal.Release(Marshal.GetIUnknownForObject(o)) == 0 && Refused("o", () => Create(o));
        });
        Check("an aggregated object is refused", () => {
            var o = new Inner();
            Create(o);
            return Refused("o", () => Create(o));
        });
        Check("also after the inner was released", () => {
            var o = new Inner();
            return Marshal.Release(Create(o).Inner) == 0 && Refused("o", () => Create(o));
        });
        Check("no outer object", () => Refused("pOuter", () => Marshal.CreateAggregatedObject(IntPtr.Zero, new Inner())));
        Check("no object", () => Refused("o", () => Marshal.CreateAggregatedObject(new Outer().Pointer, (object)null)));
        Check("the outer is not used after the inner is released", () => {
            var o = new Inner();
            var outer = Create(o);
            bool released = Marshal.Release(outer.Inner) == 0;
            int queries = outer.Queries, references = outer.References;
            IntPtr p = Marshal.GetComInterfaceForObject(o, typeof(IInner));
            return released && Call(p) == 42 && Query(p, iid) == p && outer.Queries == queries && outer.References == references;
        });
        Console.WriteLine(failures + " failures");
        return failures;
    }

    static readonly Outer alive = new Outer();

    static IntPtr Collectable(out WeakReference weak)
    {
        var o = new Inner();
        weak = new WeakReference(o);
        return Marshal.CreateAggregatedObject(alive.Pointer, o);
    }
}
