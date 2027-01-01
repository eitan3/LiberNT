/*
 * PROJECT:     LiberNT Wine Mono tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests Boolean and character arrays that native code passes to managed code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
using System;
using System.Runtime.InteropServices;

public static class P
{
    [DllImport("user32.dll")]
    static extern IntPtr CallWindowProcW(IntPtr proc, IntPtr a, IntPtr b, IntPtr c, IntPtr d);

    static string seen;

    static string Show(char[] a)
    {
        if (a == null) return "null";
        string s = a.Length + ":";
        foreach (char c in a) s += ((int)c).ToString("x") + ",";
        return s;
    }
    static string Show(bool[] a)
    {
        if (a == null) return "null";
        string s = a.Length + ":";
        foreach (bool b in a) s += b + ",";
        return s;
    }
    static void Change(bool[] a) { if (a != null) for (int i = 0; i < a.Length; i++) a[i] = !a[i]; }
    static void Change(char[] a) { if (a != null) for (int i = 0; i < a.Length; i++) a[i] = (char)('P' + i); }

    delegate IntPtr BoolIn([In, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolPlain([MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolInOut([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolOut([Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolVariant([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.VariantBool, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolByte([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.U1, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolSByte([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.I1, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    delegate IntPtr BoolConst([In, Out, MarshalAs(UnmanagedType.LPArray, SizeConst = 2)] bool[] a, IntPtr n, IntPtr c, IntPtr d);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet = CharSet.Unicode)]
    delegate IntPtr CharWide([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] char[] a, IntPtr n, IntPtr c, IntPtr d);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet = CharSet.Ansi)]
    delegate IntPtr CharNarrow([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] char[] a, IntPtr n, IntPtr c, IntPtr d);
    [UnmanagedFunctionPointer(CallingConvention.Winapi, CharSet = CharSet.Unicode)]
    delegate IntPtr CharWideIn([In, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] char[] a, IntPtr n, IntPtr c, IntPtr d);

    [ComVisible(true), Guid("5d0a3f1c-7f0e-4c86-9a8e-0d3f4f0b6c11"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    public interface ITake
    {
        [PreserveSig] int Bools([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c);
        [PreserveSig] int Chars([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] char[] a, IntPtr n, IntPtr c);
        [PreserveSig] int BoolsIn([In, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c);
        [PreserveSig] int BoolsByte([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.U1, SizeParamIndex = 1)] bool[] a, IntPtr n, IntPtr c);
    }
    [ComVisible(true), ClassInterface(ClassInterfaceType.None)]
    public class Taker : ITake
    {
        public int Bools(bool[] a, IntPtr n, IntPtr c) { seen = Show(a); Change(a); return 0; }
        public int Chars(char[] a, IntPtr n, IntPtr c) { seen = Show(a); Change(a); return 0; }
        public int BoolsIn(bool[] a, IntPtr n, IntPtr c) { seen = Show(a); Change(a); return 0; }
        public int BoolsByte(bool[] a, IntPtr n, IntPtr c) { seen = Show(a); Change(a); return 0; }
    }

    static IntPtr B(bool[] a) { seen = Show(a); Change(a); return IntPtr.Zero; }
    static IntPtr C(char[] a) { seen = Show(a); Change(a); return IntPtr.Zero; }

    static readonly byte[] BoolData = { 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0xff, 0xff, 0xff, 0xff };
    static readonly byte[] CharData = { 0x41, 0, 0xd0, 0x05, 0x43, 0, 0x44, 0, 0x45, 0, 0x46, 0, 0x47, 0, 0x48, 0 };

    static string Run(int test, bool nothing)
    {
        byte[] data = test == 8 || test == 9 || test == 10 || test == 12 ? CharData : BoolData;
        IntPtr mem = Marshal.AllocHGlobal(16), n = (IntPtr)3, z = IntPtr.Zero;
        Delegate f = null;
        seen = "not called";
        Marshal.Copy(data, 0, mem, 16);
        switch (test)
        {
            case 0: f = new BoolIn((a, b, c, d) => B(a)); break;
            case 1: f = new BoolPlain((a, b, c, d) => B(a)); break;
            case 2: f = new BoolInOut((a, b, c, d) => B(a)); break;
            case 3: f = new BoolOut((a, b, c, d) => B(a)); break;
            case 4: f = new BoolVariant((a, b, c, d) => B(a)); break;
            case 5: f = new BoolByte((a, b, c, d) => B(a)); break;
            case 6: f = new BoolSByte((a, b, c, d) => B(a)); break;
            case 7: f = new BoolConst((a, b, c, d) => B(a)); break;
            case 8: f = new CharWide((a, b, c, d) => C(a)); break;
            case 9: f = new CharNarrow((a, b, c, d) => C(a)); break;
            case 10: f = new CharWideIn((a, b, c, d) => C(a)); break;
        }
        string r;
        try
        {
            IntPtr arg = nothing ? z : mem;
            if (f != null)
            {
                CallWindowProcW(Marshal.GetFunctionPointerForDelegate(f), arg, n, z, z);
                GC.KeepAlive(f);
                r = "";
            }
            else
            {
                IntPtr itf = Marshal.GetComInterfaceForObject(new Taker(), typeof(ITake));
                IntPtr slot = Marshal.ReadIntPtr(Marshal.ReadIntPtr(itf), (3 + test - 11) * IntPtr.Size);
                r = CallWindowProcW(slot, itf, arg, n, z).ToInt64().ToString("x") + " ";
                Marshal.Release(itf);
            }
        }
        catch (Exception e) { r = e.GetType().Name + " "; }
        byte[] after = new byte[16];
        Marshal.Copy(mem, after, 0, 16);
        Marshal.FreeHGlobal(mem);
        return r + seen + " " + BitConverter.ToString(after).Replace("-", "");
    }

    static readonly string[,] Expected =
    {
        { "Boolean array, [In]", "3:True,False,True, 010000000000000000010000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "Boolean array", "3:True,False,True, 010000000000000000010000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "Boolean array, [In, Out]", "3:True,False,True, 000000000100000000000000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "Boolean array, [Out]", "3:False,False,False, 010000000100000001000000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "VARIANT_BOOL array", "3:True,False,False, 0000FFFFFFFF000000010000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "one-byte Boolean array, U1", "3:True,False,False, 000101000000000000010000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "one-byte Boolean array, I1", "3:True,False,False, 000101000000000000010000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "Boolean array of fixed size", "2:True,False, 000000000100000000010000FFFFFFFF", "null 010000000000000000010000FFFFFFFF" },
        { "Unicode character array", "3:41,5d0,43, 50005100520044004500460047004800", "null 4100D005430044004500460047004800" },
        { "ANSI character array", "3:41,0,d0, 50515205430044004500460047004800", "null 4100D005430044004500460047004800" },
        { "Unicode character array, [In]", "3:41,5d0,43, 4100D005430044004500460047004800", "null 4100D005430044004500460047004800" },
        { "COM Boolean array", "0 3:True,False,False, 0000FFFFFFFF000000010000FFFFFFFF", "0 null 010000000000000000010000FFFFFFFF" },
        { "COM character array", "0 3:41,5d0,43, 50005100520044004500460047004800", "0 null 4100D005430044004500460047004800" },
        { "COM Boolean array, [In]", "0 3:True,False,False, 010000000000000000010000FFFFFFFF", "0 null 010000000000000000010000FFFFFFFF" },
        { "COM one-byte Boolean array", "0 3:True,False,False, 000101000000000000010000FFFFFFFF", "0 null 010000000000000000010000FFFFFFFF" },
    };

    static int Main(string[] args)
    {
        int failures = 0, checks = 0;
        for (int i = 0; i < 15; i++)
        {
            if (args.Length > 0 && int.Parse(args[0]) != i) continue;
            for (int j = 0; j < 2; j++)
            {
                string got = Run(i, j == 1);
                bool passed = got == Expected[i, 1 + j];
                checks++;
                if (!passed) failures++;
                Console.WriteLine("{0} {1}{2}: {3}", passed ? "ok  " : "FAIL", Expected[i, 0], j == 1 ? ", NULL" : "", got);
            }
        }
        Console.WriteLine(checks + " checks, " + failures + " failures");
        return failures;
    }
}
