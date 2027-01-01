/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test SAFEARRAY fields of structures passed between .NET and native code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

[StructLayout(LayoutKind.Sequential)]
public struct Plain
{
    public int Before;
    [MarshalAs(UnmanagedType.SafeArray)] public int[] Numbers;
    [MarshalAs(UnmanagedType.SafeArray)] public string[] Names;
    public int After;
}

[StructLayout(LayoutKind.Sequential)]
public struct Typed
{
    [MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN)] public object[] Objects;
    [MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_VARIANT)] public object[] Values;
}

[StructLayout(LayoutKind.Sequential)]
public struct Single
{
    [MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN)] public object[] Objects;
}

[StructLayout(LayoutKind.Sequential)]
public class Outer
{
    public int Before;
    public Single Inner;
    public int After;
}

static class Program
{
    delegate void Raw(IntPtr data, int count);
    delegate void RefSingle(ref Single data, int count);
    delegate void OutSingle(out Single data, int count);
    delegate void ValueSingle(Single data, int count);

    [DllImport("kernel32")] static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protect);
    [DllImport("kernel32")] static extern int SetErrorMode(int mode);
    [DllImport("oleaut32")] static extern int SafeArrayGetDim(IntPtr array);
    [DllImport("oleaut32")] static extern int SafeArrayGetVartype(IntPtr array, out short type);
    [DllImport("oleaut32")] static extern int SafeArrayGetLBound(IntPtr array, int dimension, out int bound);
    [DllImport("oleaut32")] static extern int SafeArrayGetUBound(IntPtr array, int dimension, out int bound);
    [DllImport("oleaut32")] static extern int SafeArrayPtrOfIndex(IntPtr array, ref int index, out IntPtr element);
    [DllImport("oleaut32")] static extern int SafeArrayPutElement(IntPtr array, ref int index, IntPtr element);
    [DllImport("oleaut32")] static extern int SafeArrayDestroy(IntPtr array);
    [DllImport("oleaut32")] static extern IntPtr SafeArrayCreateVector(short type, int lower, int count);

    const short VT_I4 = 3, VT_BSTR = 8, VT_VARIANT = 12, VT_UNKNOWN = 13;
    static readonly int P = IntPtr.Size;
    static readonly List<Delegate> keep = new List<Delegate>();
    static int failures, index, only;

    static IntPtr Thunk(Delegate d)
    {
        keep.Add(d);
        long target = Marshal.GetFunctionPointerForDelegate(d).ToInt64();
        IntPtr code = VirtualAlloc(IntPtr.Zero, (IntPtr)32, 0x3000, 0x40);
        byte[] b;
        if (P == 8) { b = new byte[14]; b[0] = 0xff; b[1] = 0x25; BitConverter.GetBytes(target).CopyTo(b, 6); }
        else { b = new byte[6]; b[0] = 0x68; BitConverter.GetBytes((int)target).CopyTo(b, 1); b[5] = 0xc3; }
        Marshal.Copy(b, 0, code, b.Length);
        return code;
    }

    static T ToNative<T>(Raw body) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Thunk(body), typeof(T)); }
    static Raw ToManaged(Delegate body) { return (Raw)Marshal.GetDelegateForFunctionPointer(Thunk(body), typeof(Raw)); }
    static int Refs(IntPtr p) { Marshal.AddRef(p); return Marshal.Release(p); }

    static bool Shape(IntPtr array, short type, int count)
    {
        short actual; int lower, upper;
        return array != IntPtr.Zero && SafeArrayGetDim(array) == 1 && SafeArrayGetVartype(array, out actual) == 0 && actual == type &&
            SafeArrayGetLBound(array, 1, out lower) == 0 && lower == 0 && SafeArrayGetUBound(array, 1, out upper) == 0 && upper == count - 1;
    }

    static IntPtr Element(IntPtr array, int i)
    {
        IntPtr p;
        if (SafeArrayPtrOfIndex(array, ref i, out p) != 0) throw new Exception("SafeArrayPtrOfIndex");
        return p;
    }

    static IntPtr Objects(IntPtr unknown)
    {
        IntPtr array = SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
        int i = 0;
        if (SafeArrayPutElement(array, ref i, unknown) != 0) throw new Exception("SafeArrayPutElement");
        return array;
    }

    static IntPtr Zeroed(int size)
    {
        IntPtr m = Marshal.AllocCoTaskMem(size);
        for (int i = 0; i < size; i++) Marshal.WriteByte(m, i, 0);
        return m;
    }

    static void Check(string name, Func<bool> f)
    {
        bool ok = false;
        if (++index != only && only != 0) return;
        try { ok = f(); } catch (Exception e) { name += " [" + e.GetType().Name + "]"; }
        if (!ok) failures++;
        Console.WriteLine((ok ? "ok   " : "FAIL ") + name);
        Console.Out.Flush();
    }

    static int Main(string[] args)
    {
        SetErrorMode(3);
        if (args.Length != 0) only = int.Parse(args[0]);
        object one = new object(), two = new object();
        IntPtr u1 = Marshal.GetIUnknownForObject(one), u2 = Marshal.GetIUnknownForObject(two);

        Check("to native: int[] and string[]", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Plain)));
            Marshal.StructureToPtr(new Plain { Before = 11, Numbers = new int[] { 4, 5, 6 }, Names = new string[] { "ab", null, "c" }, After = 22 }, m, false);
            IntPtr n = Marshal.ReadIntPtr(m, P), s = Marshal.ReadIntPtr(m, 2 * P);
            return Marshal.ReadInt32(m) == 11 && Marshal.ReadInt32(m, 3 * P) == 22 && Shape(n, VT_I4, 3) && Marshal.ReadInt32(Element(n, 0)) == 4 && Marshal.ReadInt32(Element(n, 2)) == 6 &&
                Shape(s, VT_BSTR, 3) && Marshal.PtrToStringBSTR(Marshal.ReadIntPtr(Element(s, 0))) == "ab" && Marshal.ReadIntPtr(Element(s, 1)) == IntPtr.Zero && Marshal.PtrToStringBSTR(Marshal.ReadIntPtr(Element(s, 2))) == "c"; });
        Check("to native: object[] as IUnknown and VARIANT", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Typed)));
            Marshal.StructureToPtr(new Typed { Objects = new object[] { one, null }, Values = new object[] { 7, "xy" } }, m, false);
            IntPtr o = Marshal.ReadIntPtr(m), v = Marshal.ReadIntPtr(m, P);
            return Shape(o, VT_UNKNOWN, 2) && Marshal.ReadIntPtr(Element(o, 0)) == u1 && Marshal.ReadIntPtr(Element(o, 1)) == IntPtr.Zero &&
                Shape(v, VT_VARIANT, 2) && (int)Marshal.GetObjectForNativeVariant(Element(v, 0)) == 7 && (string)Marshal.GetObjectForNativeVariant(Element(v, 1)) == "xy"; });
        Check("to native: null and empty arrays", () => {
            IntPtr m = Marshal.AllocCoTaskMem(Marshal.SizeOf(typeof(Plain)));
            for (int i = 0; i < Marshal.SizeOf(typeof(Plain)); i++) Marshal.WriteByte(m, i, 0xcc);
            Marshal.StructureToPtr(new Plain { Names = new string[0] }, m, false);
            return Marshal.ReadIntPtr(m, P) == IntPtr.Zero && Shape(Marshal.ReadIntPtr(m, 2 * P), VT_BSTR, 0); });
        Check("to .NET: int[] and string[], native arrays stay", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Plain))), n = SafeArrayCreateVector(VT_I4, 0, 2), s = SafeArrayCreateVector(VT_BSTR, 0, 2);
            Marshal.WriteInt32(Element(n, 0), 8); Marshal.WriteInt32(Element(n, 1), 9); Marshal.WriteIntPtr(Element(s, 1), Marshal.StringToBSTR("yes"));
            Marshal.WriteInt32(m, 33); Marshal.WriteIntPtr(m, P, n); Marshal.WriteIntPtr(m, 2 * P, s); Marshal.WriteInt32(m, 3 * P, 44);
            Plain p = (Plain)Marshal.PtrToStructure(m, typeof(Plain));
            return p.Before == 33 && p.After == 44 && p.Numbers.Length == 2 && p.Numbers[0] == 8 && p.Numbers[1] == 9 && p.Names.Length == 2 && p.Names[0] == null && p.Names[1] == "yes" &&
                SafeArrayDestroy(n) == 0 && SafeArrayDestroy(s) == 0; });
        Check("to .NET: objects and null arrays", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Typed)));
            Marshal.WriteIntPtr(m, Objects(u1));
            Typed t = (Typed)Marshal.PtrToStructure(m, typeof(Typed));
            return t.Objects.Length == 1 && t.Objects[0] == one && t.Values == null; });
        Check("DestroyStructure frees the array", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Typed))); int before = Refs(u1);
            Marshal.StructureToPtr(new Typed { Objects = new object[] { one } }, m, false); int held = Refs(u1);
            Marshal.DestroyStructure(m, typeof(Typed));
            return held == before + 1 && Refs(u1) == before; });
        Check("StructureToPtr frees the old array only when asked", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Single))); int before = Refs(u1);
            Marshal.StructureToPtr(new Single { Objects = new object[] { one } }, m, false); IntPtr old = Marshal.ReadIntPtr(m);
            Marshal.StructureToPtr(new Single { Objects = new object[] { two } }, m, false); int kept = Refs(u1);
            Marshal.WriteIntPtr(m, old);
            Marshal.StructureToPtr(new Single(), m, true);
            return kept == before + 1 && Refs(u1) == before && Marshal.ReadIntPtr(m) == IntPtr.Zero; });
        Check("nested structure in a class", () => {
            IntPtr m = Zeroed(Marshal.SizeOf(typeof(Outer))); int before = Refs(u1);
            Marshal.StructureToPtr(new Outer { Before = 1, Inner = new Single { Objects = new object[] { one } }, After = 2 }, m, false);
            Outer o = new Outer(); Marshal.PtrToStructure(m, o);
            bool r = Marshal.ReadInt32(m, 2 * P) == 2 && o.Before == 1 && o.Inner.Objects.Length == 1 && o.Inner.Objects[0] == one && o.After == 2;
            Marshal.DestroyStructure(m, typeof(Outer));
            return r && Refs(u1) == before; });
        Check("call with the structure by value, references balanced", () => { bool r = false; int before = Refs(u1);
            ToNative<ValueSingle>((p, n) => r = Shape(p, VT_UNKNOWN, 1) && Marshal.ReadIntPtr(Element(p, 0)) == u1)(new Single { Objects = new object[] { one } }, 1);
            return r && Refs(u1) == before; });
        Check("call with ref, native code replaces the array", () => { bool r = false; int b1 = Refs(u1), b2 = Refs(u2);
            Single s = new Single { Objects = new object[] { one } };
            ToNative<RefSingle>((p, n) => { IntPtr a = Marshal.ReadIntPtr(p); r = Shape(a, VT_UNKNOWN, 1) && Marshal.ReadIntPtr(Element(a, 0)) == u1; SafeArrayDestroy(a); Marshal.WriteIntPtr(p, Objects(u2)); })(ref s, 1);
            return r && s.Objects.Length == 1 && s.Objects[0] == two && Refs(u1) == b1 && Refs(u2) == b2; });
        Check("call with out, references balanced", () => { Single s; int before = Refs(u2);
            ToNative<OutSingle>((p, n) => Marshal.WriteIntPtr(p, Objects(u2)))(out s, 1);
            return s.Objects.Length == 1 && s.Objects[0] == two && Refs(u2) == before; });
        Check("native code calls .NET with ref", () => { IntPtr m = Zeroed(P); object seen = null;
            Marshal.WriteIntPtr(m, Objects(u1));
            ToManaged((RefSingle)((ref Single s, int n) => { seen = s.Objects[0]; s.Objects = new object[] { two, null }; }))(m, 1);
            IntPtr a = Marshal.ReadIntPtr(m);
            return seen == one && Shape(a, VT_UNKNOWN, 2) && Marshal.ReadIntPtr(Element(a, 0)) == u2; });

        Console.WriteLine(index + " checks, " + failures + " failures");
        return failures;
    }
}
