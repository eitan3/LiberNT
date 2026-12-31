/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test .NET enumerators passed to native code as IEnumVARIANT
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.CustomMarshalers;

[ComVisible(true), Guid("6d3f0a51-6a0e-4c53-9a55-0d7a6f3c1c01"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IItems
{
    [return: MarshalAs(UnmanagedType.CustomMarshaler, MarshalTypeRef = typeof(EnumeratorToEnumVariantMarshaler))]
    IEnumerator GetEnumerator();
}

[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Items : IItems
{
    public IEnumerator GetEnumerator() { return Program.List().GetEnumerator(); }
}

static class Program
{
    delegate int NextFn(IntPtr self, uint count, IntPtr elements, IntPtr fetched);
    delegate int SkipFn(IntPtr self, uint count);
    delegate int ResetFn(IntPtr self);
    delegate int CloneFn(IntPtr self, out IntPtr copy);
    delegate int ReleaseFn(IntPtr self);

    static readonly int VariantSize = 8 + 2 * IntPtr.Size;
    static int failures;

    public static ArrayList List() { return new ArrayList(new object[] { 7, "two", null, 2.5 }); }

    static void Check(string name, Func<bool> f)
    {
        bool ok = false;
        string error = "";
        try { ok = f(); } catch (Exception e) { error = " [" + e.GetType().Name + "]"; }
        if (!ok) failures++;
        Console.WriteLine((ok ? "ok   " : "FAIL ") + name + error);
    }

    static T Method<T>(IntPtr p, int slot) where T : class
    {
        IntPtr table = Marshal.ReadIntPtr(p);
        return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(table, slot * IntPtr.Size), typeof(T));
    }

    static IntPtr Native() { return EnumeratorToEnumVariantMarshaler.GetInstance("").MarshalManagedToNative(List().GetEnumerator()); }

    static int Next(IntPtr p, int count, bool wantFetched, out uint fetched, out object[] values)
    {
        IntPtr buffer = Marshal.AllocCoTaskMem(count * VariantSize), number = Marshal.AllocCoTaskMem(4);
        for (int i = 0; i < count * VariantSize; i++) Marshal.WriteByte(buffer, i, 0);
        Marshal.WriteInt32(number, 99);
        int hr = Method<NextFn>(p, 3)(p, (uint)count, buffer, wantFetched ? number : IntPtr.Zero);
        fetched = (uint)Marshal.ReadInt32(number);
        values = Marshal.GetObjectsForNativeVariants(buffer, count);
        Marshal.FreeCoTaskMem(buffer);
        Marshal.FreeCoTaskMem(number);
        return hr;
    }

    static int Main()
    {
        uint n;
        object[] v;
        Check("one by one until the end", () => {
            IntPtr p = Native();
            foreach (object expected in List())
                if (Next(p, 1, true, out n, out v) != 0 || n != 1 || !Equals(v[0], expected)) return false;
            return Next(p, 1, true, out n, out v) == 1 && n == 0;
        });
        Check("several at once", () => {
            IntPtr p = Native();
            if (Next(p, 3, true, out n, out v) != 0 || n != 3 || !Equals(v[0], 7) || !Equals(v[1], "two") || v[2] != null) return false;
            return Next(p, 3, true, out n, out v) == 1 && n == 1 && Equals(v[0], 2.5) && v[1] == null;
        });
        Check("one without a count", () => {
            IntPtr p = Native();
            return Next(p, 1, false, out n, out v) == 0 && n == 99 && Equals(v[0], 7);
        });
        Check("skip", () => {
            IntPtr p = Native();
            if (Method<SkipFn>(p, 4)(p, 3) != 0 || Next(p, 1, true, out n, out v) != 0 || !Equals(v[0], 2.5)) return false;
            return Method<SkipFn>(p, 4)(p, 1) == 1;
        });
        Check("reset", () => {
            IntPtr p = Native();
            Next(p, 2, true, out n, out v);
            return Method<ResetFn>(p, 5)(p) == 0 && Next(p, 1, true, out n, out v) == 0 && Equals(v[0], 7);
        });
        Check("clone keeps its own position", () => {
            IntPtr p = Native(), copy;
            Next(p, 1, true, out n, out v);
            if (Method<CloneFn>(p, 6)(p, out copy) != 0 || copy == IntPtr.Zero) return false;
            Next(p, 2, true, out n, out v);
            return Next(copy, 1, true, out n, out v) == 0 && Equals(v[0], "two");
        });
        Check("returned by a method called from native code", () => {
            IntPtr items = Marshal.GetComInterfaceForObject(new Items(), typeof(IItems)), p;
            if (Method<CloneFn>(items, 3)(items, out p) != 0 || p == IntPtr.Zero) return false;
            return Next(p, 1, true, out n, out v) == 0 && n == 1 && Equals(v[0], 7);
        });
        Check("back to .NET", () => {
            IEnumerator e = (IEnumerator)EnumeratorToEnumVariantMarshaler.GetInstance("").MarshalNativeToManaged(Native());
            foreach (object expected in List())
                if (!e.MoveNext() || !Equals(e.Current, expected)) return false;
            return !e.MoveNext();
        });
        Check("clean up", () => {
            ICustomMarshaler m = EnumeratorToEnumVariantMarshaler.GetInstance("");
            IntPtr p = Native();
            Marshal.AddRef(p);
            m.CleanUpManagedData(List().GetEnumerator());
            m.CleanUpNativeData(p);
            return Marshal.Release(p) == 0;
        });
        Console.WriteLine(failures + " failures");
        return failures;
    }
}
