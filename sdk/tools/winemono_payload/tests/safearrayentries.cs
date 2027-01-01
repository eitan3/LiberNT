/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test empty and unsuitable entries of SAFEARRAY parameters
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

static class Program
{
    delegate void Raw(IntPtr array, int count);
    delegate void Strings([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_BSTR)] string[] a, int count);
    delegate void Unknowns([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN)] object[] a, int count);
    delegate void Variants([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_VARIANT)] object[] a, int count);
    delegate void Integers([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] object[] a, int count);
    delegate void OutStrings([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_BSTR)] out string[] a, int count);

    [DllImport("kernel32")] static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protect);
    [DllImport("kernel32")] static extern int SetErrorMode(int mode);
    [DllImport("oleaut32")] static extern int SafeArrayPtrOfIndex(IntPtr array, ref int index, out IntPtr element);
    [DllImport("oleaut32")] static extern IntPtr SafeArrayCreateVector(short type, int lower, int count);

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

    static IntPtr Element(IntPtr array, int i)
    {
        IntPtr p;
        if (SafeArrayPtrOfIndex(array, ref i, out p) != 0) throw new Exception("SafeArrayPtrOfIndex");
        return p;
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
        object one = new object();
        IntPtr unknown = Marshal.GetIUnknownForObject(one);

        Check("null string", () => { bool r = false;
            ToNative<Strings>((a, n) => r = Marshal.ReadIntPtr(Element(a, 0)) == IntPtr.Zero && Marshal.PtrToStringBSTR(Marshal.ReadIntPtr(Element(a, 1))) == "b")(new string[] { null, "b" }, 2); return r; });
        Check("null object as IUnknown", () => { bool r = false;
            ToNative<Unknowns>((a, n) => r = Marshal.ReadIntPtr(Element(a, 0)) == IntPtr.Zero && Marshal.ReadIntPtr(Element(a, 1)) == unknown)(new object[] { null, one }, 2); return r; });
        Check("null object as VARIANT", () => { bool r = false;
            ToNative<Variants>((a, n) => r = Marshal.ReadInt16(Element(a, 0)) == 0 && Marshal.ReadInt16(Element(a, 1)) == 3)(new object[] { null, 5 }, 2); return r; });
        Check("unsuitable object is an exception for the caller", () => { bool called = false;
            Integers f = ToNative<Integers>((a, n) => called = true);
            try { f(new object[] { 1, "x" }, 2); } catch (Exception) { return !called; } return false; });
        Check("unsuitable native array is an exception for the caller", () => { string[] r;
            OutStrings f = ToNative<OutStrings>((p, n) => { IntPtr a = SafeArrayCreateVector(3, 0, 1); Marshal.WriteInt32(Element(a, 0), 6); Marshal.WriteIntPtr(p, a); });
            try { f(out r, 1); } catch (Exception) { return true; } return false; });

        Console.WriteLine(index + " checks, " + failures + " failures");
        return failures;
    }
}
