/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test that unusual parameter types raise an exception instead of ending the program
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;

static class Program
{
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr CallWindowProcW(IntPtr f, IntPtr a, IntPtr b, IntPtr c, IntPtr d);
    [DllImport("kernel32")] static extern int SetErrorMode(int mode);
    [DllImport("kernel32", EntryPoint = "GetTickCount")] static extern int WithMarshaler([MarshalAs(UnmanagedType.CustomMarshaler, MarshalTypeRef = typeof(Nothing))] int a);

    public class Nothing : ICustomMarshaler
    {
        public static ICustomMarshaler GetInstance(string cookie) { return new Nothing(); }
        public void CleanUpManagedData(object o) { }
        public void CleanUpNativeData(IntPtr p) { }
        public int GetNativeDataSize() { return -1; }
        public IntPtr MarshalManagedToNative(object o) { return IntPtr.Zero; }
        public object MarshalNativeToManaged(IntPtr p) { return null; }
    }

    delegate int[] ReturnsInts(IntPtr a, IntPtr b, IntPtr c, IntPtr d);
    delegate bool[] ReturnsBools(IntPtr a, IntPtr b, IntPtr c, IntPtr d);
    delegate IntPtr OutSafeArray([Out, MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] int[] a, IntPtr b, IntPtr c, IntPtr d);
    delegate IntPtr InOutSafeArray([In, Out, MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] int[] a, IntPtr b, IntPtr c, IntPtr d);
    struct WithCurrency { public int A; [MarshalAs(UnmanagedType.Currency)] public decimal B; }

    static string Call(Delegate d)
    {
        IntPtr r = CallWindowProcW(Marshal.GetFunctionPointerForDelegate(d), IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
        GC.KeepAlive(d);
        return "result " + (r == IntPtr.Zero ? "zero" : "not zero");
    }

    /* Name, result on Windows 11 with .NET Framework, known difference of Mono */
    static readonly string[,] Cases =
    {
        { "returns int[]", "MarshalDirectiveException", null },
        { "returns bool[]", "MarshalDirectiveException", null },
        { "[Out] SAFEARRAY by value", "result not zero", "MarshalDirectiveException" },
        { "[In, Out] SAFEARRAY by value", "result not zero", "MarshalDirectiveException" },
        { "marshaler on int", "MarshalDirectiveException", null },
        { "structure with Currency", "size 16", "size 24" },
    };

    static string Run(int i)
    {
        switch (i)
        {
            case 0: return Call(new ReturnsInts((a, b, c, d) => new[] { 1, 2 }));
            case 1: return Call(new ReturnsBools((a, b, c, d) => new[] { true, false }));
            case 2: return Call(new OutSafeArray((a, b, c, d) => (IntPtr)(a == null ? 1 : 0)));
            case 3: return Call(new InOutSafeArray((a, b, c, d) => (IntPtr)(a == null ? 1 : 0)));
            case 4: WithMarshaler(3); return "called";
            default: return "size " + Marshal.SizeOf(typeof(WithCurrency));
        }
    }

    static int Main(string[] args)
    {
        SetErrorMode(3);
        if (args.Length > 0)
        {
            try { Console.WriteLine(Run(int.Parse(args[0]))); }
            catch (Exception e) { Console.WriteLine(e.GetType().Name); }
            return 0;
        }
        int failures = 0;
        for (int i = 0; i < Cases.GetLength(0); i++)
        {
            var info = new ProcessStartInfo(typeof(Program).Assembly.Location, i.ToString()) { UseShellExecute = false, RedirectStandardOutput = true };
            using (Process p = Process.Start(info))
            {
                string text = p.StandardOutput.ReadToEnd().Trim();
                p.WaitForExit();
                bool ok = p.ExitCode == 0 && text == Cases[i, 1], known = p.ExitCode == 0 && text == Cases[i, 2];
                if (!ok && !known) failures++;
                Console.WriteLine("{0} {1}: {2}, exit code {3:x}", ok ? "ok   " : known ? "todo " : "FAIL ", Cases[i, 0], text, p.ExitCode);
            }
        }
        Console.WriteLine("{0} checks, {1} failures", Cases.GetLength(0), failures);
        return failures;
    }
}
