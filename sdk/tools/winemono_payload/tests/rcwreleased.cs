/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the use of COM objects after Marshal.ReleaseComObject
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;

static class Program
{
    [DllImport("kernel32")]
    static extern int SetErrorMode(int mode);
    [DllImport("ole32")]
    static extern int CreateStreamOnHGlobal(IntPtr memory, bool deleteOnRelease, out IStream stream);
    [DllImport("ole32")]
    static extern int GetHGlobalFromStream(IStream stream, out IntPtr memory);
    [DllImport("ole32", EntryPoint = "GetHGlobalFromStream")]
    static extern int GetHGlobalFromUnknown([MarshalAs(UnmanagedType.IUnknown)] object stream, out IntPtr memory);

    static int failures, index, only;

    static IStream Released()
    {
        IStream stream;
        Marshal.ThrowExceptionForHR(CreateStreamOnHGlobal(IntPtr.Zero, true, out stream));
        stream.Commit(0);
        Marshal.ReleaseComObject(stream);
        return stream;
    }

    static void Check(string name, Action<IStream> use)
    {
        string got = "nothing";
        if (++index != only && only != 0) return;
        try { use(Released()); } catch (Exception e) { got = e.GetType().Name; }
        bool ok = got == "InvalidComObjectException";
        if (!ok) failures++;
        Console.WriteLine((ok ? "ok   " : "FAIL ") + name + (ok ? "" : ", got " + got));
    }

    static int Main(string[] args)
    {
        SetErrorMode(3);
        if (args.Length != 0) only = int.Parse(args[0]);
        IntPtr p;
        Check("interface call", s => s.Commit(0));
        Check("interface argument", s => GetHGlobalFromStream(s, out p));
        Check("IUnknown argument", s => GetHGlobalFromUnknown(s, out p));
        Check("GetIUnknownForObject", s => Marshal.GetIUnknownForObject(s));
        Check("GetComInterfaceForObject", s => Marshal.GetComInterfaceForObject(s, typeof(IStream)));
        Console.WriteLine(failures + " failures");
        return failures;
    }
}
