/*
 * PROJECT:     LiberNT Wine Mono payload tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test that native code gets its own copy of a string that it can change, keep or free
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;

[StructLayout(LayoutKind.Sequential)]
public struct Wide
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Text;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public struct Platform
{
    [MarshalAs(UnmanagedType.LPTStr)] public string Text;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public struct Nested
{
    public int Before;
    public Wide Inner;
}

[StructLayout(LayoutKind.Sequential)]
public class WideClass
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Text;
    public int Number;
}

public static class Program
{
    delegate void NPointer(IntPtr p);
    delegate IntPtr NResult();
    [return: MarshalAs(UnmanagedType.LPWStr)] delegate string MResult();
    delegate void MOut([MarshalAs(UnmanagedType.LPWStr)] out string s);
    delegate void MRef([MarshalAs(UnmanagedType.LPWStr)] ref string s);
    delegate void MInRef([In, MarshalAs(UnmanagedType.LPWStr)] ref string s);
    delegate void MOutPlatform([MarshalAs(UnmanagedType.LPTStr)] out string s);
    delegate void MRefPlatform([MarshalAs(UnmanagedType.LPTStr)] ref string s);
    delegate void MStructOut(out Wide s);
    delegate void MStructRef(ref Wide s);
    delegate void MPlatformOut(out Platform s);
    delegate void MNestedOut(out Nested s);
    delegate void MNestedRef(ref Nested s);
    delegate void MStructArray([In, Out, MarshalAs(UnmanagedType.LPArray, SizeConst = 2)] Wide[] s);
    delegate void MArray([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr, SizeConst = 2)] string[] s);
    delegate void MArrayIn([In, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr, SizeConst = 2)] string[] s);
    delegate void MArrayPlatform([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPTStr, SizeConst = 2)] string[] s);
    delegate void MClass([In, Out] WideClass s);

    static int checks, failures;
    static object keep;

    static void Check(string name, string expected, string actual)
    {
        checks++;
        if (expected == actual)
            return;
        failures++;
        Console.WriteLine("FAIL {0}: expected {1}, got {2}", name, expected, actual);
    }

    [DllImport("kernel32.dll")]
    static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protect);

    /* The runtime returns the original delegate for its own pointers, so go through a native jump. */
    static IntPtr Jump(IntPtr target)
    {
        IntPtr p = VirtualAlloc(IntPtr.Zero, new IntPtr(16), 0x3000, 0x40);
        int i = 0;
        if (IntPtr.Size == 8)
            Marshal.WriteByte(p, i++, 0x48);
        Marshal.WriteByte(p, i++, 0xB8);
        Marshal.WriteIntPtr(p, i, target);
        i += IntPtr.Size;
        Marshal.WriteByte(p, i++, 0xFF);
        Marshal.WriteByte(p, i, 0xE0);
        return p;
    }

    static T As<T>(Delegate target)
    {
        keep = target;
        return (T)(object)Marshal.GetDelegateForFunctionPointer(Jump(Marshal.GetFunctionPointerForDelegate(target)), typeof(T));
    }

    static string New(string s)
    {
        return new string(s.ToCharArray());
    }

    static IntPtr Slot(params string[] values)
    {
        IntPtr p = Marshal.AllocCoTaskMem(64);
        for (int i = 0; i < 8; i++)
            Marshal.WriteInt64(p, 8 * i, 0);
        for (int i = 0; i < values.Length; i++)
            Marshal.WriteIntPtr(p, i * IntPtr.Size, Marshal.StringToCoTaskMemUni(values[i]));
        return p;
    }

    static string Own(IntPtr text, string source)
    {
        if (text == IntPtr.Zero)
            return "null";
        string before = Marshal.PtrToStringUni(text), copy = New(source);
        Marshal.WriteInt16(text, (short)'X');
        bool own = source == copy;
        if (own)
            Marshal.FreeCoTaskMem(text);
        return before + (own ? ", own copy" : ", inside the managed string");
    }

    static void FromNative(string name, int offset, string expected, string source, Delegate target, params string[] values)
    {
        IntPtr p = Slot(values);
        As<NPointer>(target)(p);
        Check(name, expected, Own(Marshal.ReadIntPtr(p, offset), source));
    }

    static void Replace(IntPtr p, int offset, string text)
    {
        Marshal.FreeCoTaskMem(Marshal.ReadIntPtr(p, offset));
        Marshal.WriteIntPtr(p, offset, Marshal.StringToCoTaskMemUni(text));
    }

    static void Change(IntPtr p, int offset)
    {
        Marshal.WriteInt16(Marshal.ReadIntPtr(p, offset), (short)'X');
    }

    public static int Main()
    {
        int size = Marshal.SizeOf(typeof(Wide)), nested = IntPtr.Size;
        string a = New("first text"), b = New("second text");

        Check("result", "first text, own copy", Own(As<NResult>(new MResult(delegate { return a; }))(), a));
        a = New("first text");
        FromNative("out", 0, "first text, own copy", a, new MOut(delegate(out string s) { s = a; }));
        a = New("first text");
        FromNative("ref, replaced", 0, "first text, own copy", a, new MRef(delegate(ref string s) { s = a; }), "old");
        string seen = null;
        FromNative("ref, unchanged", 0, "old, own copy", "old", new MRef(delegate(ref string s) { seen = s; }), "old");
        Check("ref, seen", "old", seen);
        a = New("first text");
        FromNative("out, platform text", 0, "first text, own copy", a, new MOutPlatform(delegate(out string s) { s = a; }));
        a = New("first text");
        FromNative("out structure", 0, "first text, own copy", a, new MStructOut(delegate(out Wide s) { s.Text = a; s.Number = 1; }));
        a = New("first text");
        FromNative("ref structure", 0, "first text, own copy", a, new MStructRef(delegate(ref Wide s) { s.Text = a; }), "old");
        a = New("first text");
        FromNative("out structure, platform text", 0, "first text, own copy", a, new MPlatformOut(delegate(out Platform s) { s.Text = a; s.Number = 1; }));
        a = New("first text");
        FromNative("out nested structure", nested, "first text, own copy", a, new MNestedOut(delegate(out Nested s) { s = new Nested(); s.Inner.Text = a; }));
        a = New("first text");
        FromNative("array", IntPtr.Size, "first text, own copy", a, new MArray(delegate(string[] s) { s[1] = a; }), "old", "older");
        a = New("first text");
        FromNative("array, platform text", IntPtr.Size, "first text, own copy", a, new MArrayPlatform(delegate(string[] s) { s[1] = a; }), "old", "older");

        string m = a = New("first text");
        As<MRef>(new NPointer(delegate(IntPtr p) { }))(ref m);
        Check("to native ref, unchanged", "first text", m);
        m = a = New("first text");
        As<MRef>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(ref m);
        Check("to native ref, changed in place", "Xirst text, first text", m + ", " + a);
        m = a = New("first text");
        As<MRef>(new NPointer(delegate(IntPtr p) { if (a == "first text") { Change(p, 0); if (a == "first text") Replace(p, 0, "new"); } }))(ref m);
        Check("to native ref, replaced", "new, first text", m + ", " + a);
        m = a = New("first text");
        As<MInRef>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(ref m);
        Check("to native in ref, changed", "first text, first text", m + ", " + a);
        m = a = New("first text");
        As<MRefPlatform>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(ref m);
        Check("to native ref, platform text", "Xirst text, first text", m + ", " + a);
        m = null;
        As<MRef>(new NPointer(delegate(IntPtr p) { Check("null to native", "0", Marshal.ReadIntPtr(p).ToString()); }))(ref m);
        Check("to native ref, null", "null", m ?? "null");
        As<MOut>(new NPointer(delegate(IntPtr p) { Marshal.WriteIntPtr(p, Marshal.StringToCoTaskMemUni("new")); }))(out m);
        Check("to native out", "new", m);

        Wide w = new Wide();
        w.Text = a = New("first text");
        As<MStructRef>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(ref w);
        Check("to native ref structure, changed", "Xirst text, first text", w.Text + ", " + a);
        w.Text = a = New("first text");
        As<MStructRef>(new NPointer(delegate(IntPtr p) { Change(p, 0); if (a == "first text") Replace(p, 0, "new"); }))(ref w);
        Check("to native ref structure, replaced", "new, first text", w.Text + ", " + a);
        Nested n = new Nested();
        n.Inner.Text = a = New("first text");
        As<MNestedRef>(new NPointer(delegate(IntPtr p) { Change(p, nested); }))(ref n);
        Check("to native ref nested structure, changed", "Xirst text, first text", n.Inner.Text + ", " + a);
        WideClass c = new WideClass();
        c.Text = a = New("first text");
        As<MClass>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(c);
        Check("to native class, changed", "Xirst text, first text", c.Text + ", " + a);

        string[] l = new string[] { a = New("first text"), b };
        As<MArray>(new NPointer(delegate(IntPtr p) { Change(p, 0); if (a == "first text") Replace(p, IntPtr.Size, "new"); }))(l);
        Check("to native array, changed and replaced", "Xirst text, new, first text, second text", l[0] + ", " + l[1] + ", " + a + ", " + b);
        l = new string[] { a = New("first text"), b };
        As<MArrayIn>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(l);
        Check("to native in array, changed", "first text, first text", l[0] + ", " + a);
        l = new string[] { a = New("first text"), b };
        As<MArrayPlatform>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(l);
        Check("to native array, platform text", "Xirst text, first text", l[0] + ", " + a);
        Wide[] wl = new Wide[2];
        wl[0].Text = a = New("first text");
        As<MStructArray>(new NPointer(delegate(IntPtr p) { Change(p, 0); }))(wl);
        Check("to native structure array", "Xirst text, first text", wl[0].Text + ", " + a);

        IntPtr q = Marshal.AllocCoTaskMem(Marshal.SizeOf(typeof(Nested)));
        w.Text = a = New("first text");
        Marshal.StructureToPtr(w, q, false);
        Change(q, 0);
        Check("StructureToPtr", "first text", a);
        w.Text = b;
        if (a == "first text")
            Marshal.StructureToPtr(w, q, true);
        else
            Marshal.StructureToPtr(w, q, false);
        Check("StructureToPtr, old content destroyed", "second text", Marshal.PtrToStringUni(Marshal.ReadIntPtr(q)));
        Marshal.DestroyStructure(q, typeof(Wide));
        n.Inner.Text = a = New("first text");
        Marshal.StructureToPtr(n, q, false);
        Change(q, nested);
        Check("StructureToPtr, nested", "first text", a);
        Marshal.DestroyStructure(q, typeof(Nested));
        Marshal.FreeCoTaskMem(q);

        Console.WriteLine("stringowner {0}: {1} checks, {2} failures", IntPtr.Size * 8, checks, failures);
        return failures;
    }
}
