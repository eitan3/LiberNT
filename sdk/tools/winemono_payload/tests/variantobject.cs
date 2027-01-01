/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test which objects are offered to native code as IDispatch
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;

[ComVisible(true), Guid("b1c6a0de-3f0e-4c1e-9d3b-7a51c2d90001"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IPlain { int P(); }
[ComVisible(true), Guid("b1c6a0de-3f0e-4c1e-9d3b-7a51c2d90002"), InterfaceType(ComInterfaceType.InterfaceIsDual)] public interface IDualOne { int D(); }
[ComVisible(true), Guid("b1c6a0de-3f0e-4c1e-9d3b-7a51c2d90003"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)] public interface IDisp { int I(); }
[ComVisible(false)] public interface IHidden { int H(); }
public interface IDefault { int F(); }

[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NonePlain : IPlain { public int P() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneDual : IDualOne { public int D() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneDisp : IDisp { public int I() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NonePlainDual : IPlain, IDualOne { public int P() { return 1; } public int D() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneDualPlain : IDualOne, IPlain { public int P() { return 1; } public int D() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None), ComDefaultInterface(typeof(IPlain))] public class NoneDefaultPlain : IDualOne, IPlain { public int P() { return 1; } public int D() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneNothing { }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneHidden : IHidden { public int H() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneDefaultKind : IDefault { public int F() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)] public class AutoPlain : IPlain { public int P() { return 1; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.AutoDual)] public class DualPlain : IPlain { public int P() { return 1; } }
[ComVisible(true)] public class NoAttribute : IPlain { public int P() { return 1; } }
[ComVisible(true)] public class NoAttributeNothing { }
[ComVisible(false)] public class Invisible : IPlain { public int P() { return 1; } }
[ComVisible(false)] public class InvisibleNothing { }
[ComVisible(true)] public class FromAuto : NoAttribute { }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class NoneFromAuto : NoAttribute { }
public static class Program
{
    /* Measured on Windows 11, 64 and 32 bit. */
    static readonly System.Collections.Generic.Dictionary<string, string> Expected = new System.Collections.Generic.Dictionary<string, string>
    {
        { "NonePlain", "type 13, IDispatch InvalidCastException, query 80004002" },
        { "NoneDual", "type 9, IDispatch yes, query 00000000" },
        { "NoneDisp", "type 9, IDispatch yes, query 00000000" },
        { "NonePlainDual", "type 13, IDispatch InvalidCastException, query 80004002" },
        { "NoneDualPlain", "type 9, IDispatch yes, query 00000000" },
        { "NoneDefaultPlain", "type 13, IDispatch InvalidCastException, query 80004002" },
        { "NoneNothing", "type 9, IDispatch yes, query 00000000" },
        { "NoneHidden", "type 9, IDispatch yes, query 00000000" },
        { "NoneDefaultKind", "type 9, IDispatch yes, query 00000000" },
        { "AutoPlain", "type 9, IDispatch yes, query 00000000" },
        { "DualPlain", "type 9, IDispatch yes, query 00000000" },
        { "NoAttribute", "type 9, IDispatch yes, query 00000000" },
        { "NoAttributeNothing", "type 9, IDispatch yes, query 00000000" },
        { "Invisible", "type 13, IDispatch InvalidCastException, query 80004002" },
        { "InvisibleNothing", "type 13, IDispatch InvalidCastException, query 80004002" },
        { "FromAuto", "type 9, IDispatch yes, query 00000000" },
        { "NoneFromAuto", "type 13, IDispatch InvalidCastException, query 80004002" },
        { "Object", "type 9, IDispatch yes, query 00000000" },
        { "ArrayList", "type 9, IDispatch yes, query 00000000" },
        { "StringBuilder", "type 9, IDispatch yes, query 00000000" },
        { "Exception", "type 9, IDispatch yes, query 00000000" },
        { "MemoryStream", "type 9, IDispatch yes, query 00000000" },
        { "RuntimeType", "type 13, IDispatch InvalidCastException, query 80004002" },
    };
    static int checks, failures;

    static int Slot(IntPtr unknown, Guid id) { IntPtr p; int r = Marshal.QueryInterface(unknown, ref id, out p); if (r == 0) Marshal.Release(p); return r; }
    static void Show(string name, object o)
    {
        IntPtr v = Marshal.AllocCoTaskMem(24); for (int i = 0; i < 24; i++) Marshal.WriteByte(v, i, 0);
        string vt, dispatch, query;
        try { Marshal.GetNativeVariantForObject(o, v); vt = "" + Marshal.ReadInt16(v); } catch (Exception e) { vt = e.GetType().Name; }
        try { Marshal.Release(Marshal.GetIDispatchForObject(o)); dispatch = "yes"; } catch (Exception e) { dispatch = e.GetType().Name; }
        IntPtr u = Marshal.GetIUnknownForObject(o); query = Slot(u, new Guid("00020400-0000-0000-C000-000000000046")).ToString("x8"); Marshal.Release(u);
        string result = "type " + vt + ", IDispatch " + dispatch + ", query " + query;
        checks++;
        if (Expected[name] != result) { failures++; Console.WriteLine("FAIL " + name + ": expected " + Expected[name] + ", got " + result); }
        Marshal.FreeCoTaskMem(v);
    }
    static int Main()
    {
        foreach (object o in new object[] { new NonePlain(), new NoneDual(), new NoneDisp(), new NonePlainDual(), new NoneDualPlain(), new NoneDefaultPlain(), new NoneNothing(), new NoneHidden(), new NoneDefaultKind(), new AutoPlain(), new DualPlain(), new NoAttribute(), new NoAttributeNothing(), new Invisible(), new InvisibleNothing(), new FromAuto(), new NoneFromAuto(), new object(), new System.Collections.ArrayList(), new System.Text.StringBuilder(), new Exception(), new System.IO.MemoryStream(), typeof(int) })
            Show(o.GetType().Name, o);
        Console.WriteLine("variantobject {0}: {1} checks, {2} failures", IntPtr.Size * 8, checks, failures);
        return failures;
    }
}
