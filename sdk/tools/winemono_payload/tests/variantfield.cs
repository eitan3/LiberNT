/*
 * PROJECT:     LiberNT Wine Mono payload tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test who owns a VARIANT inside a structure that crosses between native and managed code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;

[ComVisible(true)]
public class Item { }

[StructLayout(LayoutKind.Sequential)]
public struct Managed
{
    public int Before;
    [MarshalAs(UnmanagedType.Struct)] public object Value;
    public int After;
}

[StructLayout(LayoutKind.Sequential)]
public struct Outer
{
    public int Before;
    public Managed Inner;
}

[StructLayout(LayoutKind.Sequential)]
public class ManagedClass
{
    public int Before;
    [MarshalAs(UnmanagedType.Struct)] public object Value;
    public int After;
}

[StructLayout(LayoutKind.Sequential)]
public struct NativeVariant
{
    public short Type;
    public short R1, R2, R3;
    public IntPtr Data;
    public IntPtr Data2;
}

[StructLayout(LayoutKind.Sequential)]
public struct Native
{
    public int Before;
    public int Pad;
    public NativeVariant Value;
    public int After;
    public int Pad2;
}

[StructLayout(LayoutKind.Sequential)]
public struct NativeOuter
{
    public int Before;
    public int Pad;
    public Native Inner;
}

public static class Program
{
    delegate void MByValue(Managed s);
    delegate void NByValue(Native s);
    delegate void MIn([In] ref Managed s);
    delegate void MRef(ref Managed s);
    delegate void MOut(out Managed s);
    delegate void NPointer(IntPtr s);
    delegate void MOuter(Outer s);
    delegate void NOuter(NativeOuter s);
    delegate void MClass(ManagedClass s);
    delegate void MClassInOut([In, Out] ManagedClass s);
    delegate void MArray([In, MarshalAs(UnmanagedType.LPArray, SizeConst = 2)] Managed[] s);
    delegate void MArrayInOut([In, Out, MarshalAs(UnmanagedType.LPArray, SizeConst = 2)] Managed[] s);

    static int checks, failures;
    static readonly Item item = new Item(), other = new Item();
    static IntPtr itemUnknown, otherUnknown;
    static object seen;
    static object keep;

    static int Count(IntPtr unknown)
    {
        Marshal.AddRef(unknown);
        return Marshal.Release(unknown);
    }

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

    static Native Make(IntPtr unknown)
    {
        Native n = new Native();
        n.Before = 1;
        n.After = 2;
        n.Value.Type = 13;
        n.Value.Data = unknown;
        Marshal.AddRef(unknown);
        return n;
    }

    static string State(Native n, int itemBefore, int otherBefore)
    {
        string holds = n.Value.Type == 0 ? "empty" : n.Value.Type == 9 || n.Value.Type == 13
            ? (ReferenceEquals(Marshal.GetObjectForIUnknown(n.Value.Data), item) ? "item" : ReferenceEquals(Marshal.GetObjectForIUnknown(n.Value.Data), other) ? "other" : "unknown")
            : "type " + n.Value.Type;
        return String.Format("holds {0}, item {1:+0;-0;0}, other {2:+0;-0;0}", holds, Count(itemUnknown) - itemBefore, Count(otherUnknown) - otherBefore);
    }

    static void ReplaceIn([In] ref Managed m)
    {
        seen = m.Value;
        m.Value = other;
    }

    static IntPtr Store(Native n)
    {
        IntPtr p = Marshal.AllocCoTaskMem(2 * Marshal.SizeOf(typeof(Native)));
        Marshal.StructureToPtr(n, p, false);
        Marshal.StructureToPtr(n, new IntPtr(p.ToInt64() + Marshal.SizeOf(typeof(Native))), false);
        return p;
    }

    static Native Load(IntPtr p)
    {
        return (Native)Marshal.PtrToStructure(p, typeof(Native));
    }

    static void FromNative(string name, string expected, Delegate target)
    {
        int i = Count(itemUnknown), o = Count(otherUnknown);
        IntPtr p = Store(Make(itemUnknown));
        seen = null;
        As<NPointer>(target)(p);
        Check(name, expected, (ReferenceEquals(seen, item) ? "sees item, " : seen == null ? "sees null, " : "sees another, ") + State(Load(p), i, o));
    }

    static void ToNative(string name, string expected, Action call)
    {
        int i = Count(itemUnknown), o = Count(otherUnknown);
        seen = null;
        call();
        Check(name, expected, String.Format("item {0:+0;-0;0}, other {1:+0;-0;0}", Count(itemUnknown) - i, Count(otherUnknown) - o)
              + (seen == null ? "" : ", result " + (ReferenceEquals(seen, item) ? "item" : ReferenceEquals(seen, other) ? "other" : "another")));
    }

    static void Replace(IntPtr p, bool release)
    {
        Native n = Load(p);
        if (release)
            Marshal.Release(n.Value.Data);
        Marshal.StructureToPtr(Make(otherUnknown), p, false);
    }

    public static int Main()
    {
        itemUnknown = Marshal.GetIUnknownForObject(item);
        otherUnknown = Marshal.GetIUnknownForObject(other);
        Managed s = new Managed();
        s.Value = item;
        ManagedClass c = new ManagedClass();
        c.Value = item;

        Check("size", Marshal.SizeOf(typeof(Managed)).ToString(), (IntPtr.Size == 8 ? 40 : 32).ToString());
        Check("size in the test", Marshal.SizeOf(typeof(Native)).ToString(), Marshal.SizeOf(typeof(Managed)).ToString());

        {
            int i = Count(itemUnknown), o = Count(otherUnknown);
            Native n = Make(itemUnknown);
            As<NByValue>(new MByValue(delegate(Managed m) { seen = m.Value; }))(n);
            Check("native by value", "holds item, item +1, other 0, sees item", State(n, i, o) + (ReferenceEquals(seen, item) ? ", sees item" : ", sees another"));
            i = Count(itemUnknown);
            NativeOuter no = new NativeOuter();
            no.Inner = Make(itemUnknown);
            seen = null;
            As<NOuter>(new MOuter(delegate(Outer m) { seen = m.Inner.Value; }))(no);
            Check("native nested by value", "holds item, item +1, other 0, sees item", State(no.Inner, i, o) + (ReferenceEquals(seen, item) ? ", sees item" : ", sees another"));
        }

        FromNative("native in ref", "sees item, holds item, item +1, other 0", new MIn(delegate(ref Managed m) { seen = m.Value; }));
        FromNative("native in ref, changed by managed code", "sees item, holds item, item +1, other 0", new MIn(ReplaceIn));
        FromNative("native ref, unchanged", "sees item, holds item, item +1, other 0", new MRef(delegate(ref Managed m) { seen = m.Value; }));
        FromNative("native ref, replaced", "sees item, holds other, item 0, other +1", new MRef(delegate(ref Managed m) { seen = m.Value; m.Value = other; }));
        FromNative("native ref, set to null", "sees item, holds empty, item 0, other 0", new MRef(delegate(ref Managed m) { seen = m.Value; m.Value = null; }));
        FromNative("native out", "sees null, holds other, item +1, other +1", new MOut(delegate(out Managed m) { m = new Managed(); m.Value = other; }));
        FromNative("native class", "sees item, holds item, item +1, other 0", new MClass(delegate(ManagedClass m) { seen = m.Value; }));
        FromNative("native class, changed", "sees item, holds item, item +1, other 0", new MClass(delegate(ManagedClass m) { seen = m.Value; m.Value = other; }));
        FromNative("native class in out, replaced", "sees item, holds other, item 0, other +1", new MClassInOut(delegate(ManagedClass m) { seen = m.Value; m.Value = other; }));
        {
            int i = Count(itemUnknown), o = Count(otherUnknown);
            Marshal.AddRef(itemUnknown);
            IntPtr p = Store(Make(itemUnknown));
            As<NPointer>(new MArray(delegate(Managed[] m) { seen = m[1].Value; }))(p);
            Check("native array", "holds item, item +2, other 0", State(Load(p), i, o));
            i = Count(itemUnknown);
            Marshal.AddRef(itemUnknown);
            p = Store(Make(itemUnknown));
            As<NPointer>(new MArrayInOut(delegate(Managed[] m) { seen = m[1].Value; m[0].Value = other; }))(p);
            Check("native array in out, first replaced", "holds other, item +1, other +1", State(Load(p), i, o));
        }
        {
            int i = Count(itemUnknown), o = Count(otherUnknown);
            IntPtr p = Store(Make(itemUnknown));
            Managed m = (Managed)Marshal.PtrToStructure(p, typeof(Managed));
            Check("PtrToStructure", "holds item, item +1, other 0", State(Load(p), i, o));
            i = Count(itemUnknown);
            m = new Managed();
            m.Value = item;
            Marshal.StructureToPtr(m, p, false);
            Check("StructureToPtr", "holds item, item +1, other 0", State(Load(p), i, o));
            i = Count(itemUnknown);
            m.Value = other;
            Marshal.StructureToPtr(m, p, true);
            Check("StructureToPtr, old content destroyed", "holds other, item -1, other +1", State(Load(p), i, o));
            i = Count(itemUnknown); o = Count(otherUnknown);
            Marshal.DestroyStructure(p, typeof(Managed));
            Check("DestroyStructure", "holds empty, item 0, other -1", State(Load(p), i, o));
            Outer x = new Outer();
            x.Inner.Value = item;
            p = Marshal.AllocCoTaskMem(Marshal.SizeOf(typeof(Outer)));
            i = Count(itemUnknown); o = Count(otherUnknown);
            Marshal.StructureToPtr(x, p, false);
            Marshal.DestroyStructure(p, typeof(Outer));
            Check("DestroyStructure, nested", "item 0", String.Format("item {0:+0;-0;0}", Count(itemUnknown) - i));
        }

        ToNative("managed by value", "item 0, other 0", delegate { As<MByValue>(new NByValue(delegate(Native n) { }))(s); });
        ToNative("managed nested by value", "item 0, other 0", delegate { Outer x = new Outer(); x.Inner.Value = item; As<MOuter>(new NOuter(delegate(NativeOuter n) { }))(x); });
        ToNative("managed in ref", "item 0, other 0, result item", delegate { Managed m = s; As<MIn>(new NPointer(delegate(IntPtr p) { }))(ref m); seen = m.Value; });
        ToNative("managed ref, unchanged", "item 0, other 0, result item", delegate { Managed m = s; As<MRef>(new NPointer(delegate(IntPtr p) { }))(ref m); seen = m.Value; });
        ToNative("managed ref, replaced", "item 0, other 0, result other", delegate { Managed m = s; As<MRef>(new NPointer(delegate(IntPtr p) { Replace(p, true); }))(ref m); seen = m.Value; });
        ToNative("managed out", "item 0, other 0, result other", delegate { Managed m; As<MOut>(new NPointer(delegate(IntPtr p) { Replace(p, false); }))(out m); seen = m.Value; });
        ToNative("managed class", "item 0, other 0, result item", delegate { c.Value = item; As<MClass>(new NPointer(delegate(IntPtr p) { }))(c); seen = c.Value; });
        ToNative("managed class in out, replaced", "item 0, other 0, result other", delegate { c.Value = item; As<MClassInOut>(new NPointer(delegate(IntPtr p) { Replace(p, true); }))(c); seen = c.Value; });
        ToNative("managed array", "item 0, other 0", delegate { As<MArray>(new NPointer(delegate(IntPtr p) { }))(new Managed[] { s, s }); });
        ToNative("managed array in out, first replaced", "item 0, other 0, result other", delegate { Managed[] m = new Managed[] { s, s }; As<MArrayInOut>(new NPointer(delegate(IntPtr p) { Replace(p, true); }))(m); seen = m[0].Value; });

        Console.WriteLine("variantfield {0}: {1} checks, {2} failures", IntPtr.Size * 8, checks, failures);
        return failures;
    }
}
