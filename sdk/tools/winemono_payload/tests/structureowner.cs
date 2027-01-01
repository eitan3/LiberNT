/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test who owns the memory of structure fields, arrays and VARIANTs
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

public struct Item { [MarshalAs(UnmanagedType.LPWStr)] public string Text; public int Number; }
[StructLayout(LayoutKind.Sequential)] public class Inner { [MarshalAs(UnmanagedType.LPWStr)] public string Text; public int Number; }
public struct WithItems { public int Before; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 3)] public Item[] Items; public int After; }
public struct WithInner { public int Before; public Inner Value; public int After; }
public struct WithNumbers { public int Before; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 3)] public int[] Values; public int After; }
public struct WithTexts { public int Before; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 3, ArraySubType = UnmanagedType.LPWStr)] public string[] Values; public int After; }
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] public struct WithWideChars { public int Before; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 4)] public char[] Values; public int After; }
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)] public struct WithNarrowChars { public int Before; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 4)] public char[] Values; public int After; }
[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] public struct WithFixedText { public int Before; [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 4)] public string Value; public int After; }
[StructLayout(LayoutKind.Sequential)] public class ItemsClass { public int Before; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 3)] public Item[] Items; public Inner Value; public int After; }
public struct NameThenPrice { [MarshalAs(UnmanagedType.LPWStr)] public string Name; [MarshalAs(UnmanagedType.Currency)] public decimal Price; }
public struct PriceThenName { [MarshalAs(UnmanagedType.Currency)] public decimal Price; [MarshalAs(UnmanagedType.LPWStr)] public string Name; }

[ComVisible(true), Guid("6d1f2c5b-90b5-4c0d-8f43-0c8d3a5f7b11"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IThing { int Id(); }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Thing : IThing { public int Number; public int Id() { return Number; } }
public struct Holder { public int Before; [MarshalAs(UnmanagedType.Interface)] public IThing Value; public int After; }

[ComVisible(true), Guid("6d1f2c5b-90b5-4c0d-8f43-0c8d3a5f7b12"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IWork
{
    void Items(ref WithItems value);
    void Inner(ref WithInner value);
    void NamePrice(ref NameThenPrice value);
    void PriceName(ref PriceThenName value);
    void Object(ref object value);
    void Money([MarshalAs(UnmanagedType.Currency)] ref decimal value);
    void MoneyOut([MarshalAs(UnmanagedType.Currency)] out decimal value);
    void HolderRef(ref Holder value);
    void HolderOut(out Holder value);
    void HolderIn(Holder value);
    void ClassInOut([In, Out] ItemsClass value);
    void ClassRef(ref ItemsClass value);
}

[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Work : IWork
{
    public static int Mode; public static Thing Next; public static object NextObject; public static string Seen;
    public void Items(ref WithItems value) { Seen = value.Items == null ? "null" : value.Items[0].Text; if (Mode == 1) value.Items = null; if (Mode == 2) value.Items[1].Text = "new"; }
    public void Inner(ref WithInner value) { Seen = value.Value == null ? "null" : value.Value.Text; if (Mode == 1) value.Value = null; if (Mode == 2) value.Value.Text = "new"; }
    public void NamePrice(ref NameThenPrice value) { value.Name = "new"; value.Price = decimal.MaxValue; }
    public void PriceName(ref PriceThenName value) { value.Name = "new"; value.Price = decimal.MaxValue; }
    public void Object(ref object value) { if (Mode == 1) value = null; if (Mode == 2) value = NextObject; }
    public void Money(ref decimal value) { value = 2; }
    public void MoneyOut(out decimal value) { value = 2; }
    public void HolderRef(ref Holder value) { Seen = value.Value == null ? "null" : value.Value.Id().ToString(); if (Mode == 1) value.Value = null; if (Mode == 2) value.Value = Next; }
    public void HolderOut(out Holder value) { value = new Holder(); value.Value = Next; }
    public void HolderIn(Holder value) { Seen = value.Value == null ? "null" : value.Value.Id().ToString(); }
    public void ClassInOut(ItemsClass value) { if (Mode == 1) { value.Items = null; value.Value = null; } }
    public void ClassRef(ref ItemsClass value) { if (Mode == 1) { value.Items = null; value.Value = null; } if (Mode == 2) value = null; }
}

public static class Program
{
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Raw(IntPtr self, IntPtr value);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate void NativePointer(IntPtr value);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate void PassClassRef(ref ItemsClass value);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate void PassItemsRef(ref WithItems value);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate void PassHolderRef(ref Holder value);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate void PassHolderOut(out Holder value);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate void PassTexts([MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr)] ref string[] value);
    [DllImport("kernel32.dll")] static extern void SetLastError(int error);
    [DllImport("kernel32.dll", SetLastError = true)] static extern int GetTickCount();
    [DllImport("kernel32.dll", SetLastError = true, EntryPoint = "GetLastError")] static extern int ReadLastError();
    [DllImport("kernel32.dll", SetLastError = true, EntryPoint = "SetLastError")] static extern void StoreLastError(int error);

    [DllImport("kernel32.dll")] static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protection);

    /* a real native function: the address of a delegate would give back the delegate itself */
    static IntPtr Native(Delegate target)
    {
        IntPtr entry = Marshal.GetFunctionPointerForDelegate(target), code = VirtualAlloc(IntPtr.Zero, (IntPtr)4096, 0x3000, 0x40);
        int at = 0;
        if (IntPtr.Size == 8) Marshal.WriteByte(code, at++, 0x48);
        Marshal.WriteByte(code, at++, 0xB8);
        Marshal.WriteIntPtr(code, at, entry);
        at += IntPtr.Size;
        Marshal.WriteByte(code, at++, 0xFF);
        Marshal.WriteByte(code, at, 0xE0);
        return code;
    }

    static readonly Dictionary<string, string> Expected = new Dictionary<string, string>
    {
        { "3 narrow characters for 4", "ArgumentException" },
        { "3 wide characters for 4", "ArgumentException" },
        { "4 narrow characters for 4", "abcd 9 abcd" },
        { "4 wide characters for 4", "abcd 9 abcd" },
        { "6 narrow characters for 4", "abcd 9 abcd" },
        { "6 wide characters for 4", "abcd 9 abcd" },
        { "long array of structures, last text", "c" },
        { "long array of structures, memory behind", "untouched" },
        { "long array of structures, next field", "9" },
        { "null array of structures", "zero" },
        { "null class field", "zero" },
        { "null array of numbers", "zero" },
        { "null array of texts", "zero" },
        { "null array of wide characters", "zero" },
        { "null array of narrow characters", "zero" },
        { "null fixed text", "zero" },
        { "short array of structures", "ArgumentException" },
        { "short array of numbers", "ArgumentException" },
        { "long array of numbers", "zero" },
        { "array of structures, mode 0 result", "00000000" },
        { "array of structures, mode 0 seen", "a" },
        { "array of structures, mode 0 texts", "a b c" },
        { "array of structures, mode 0 numbers", "1 1 9" },
        { "class field, mode 0 result", "00000000" },
        { "class field, mode 0 seen", "a" },
        { "class field, mode 0 text", "a 5 9" },
        { "[In, Out] class, mode 0 result", "00000000" },
        { "[In, Out] class, mode 0 texts", "a c d" },
        { "array of structures, mode 1 result", "00000000" },
        { "array of structures, mode 1 seen", "a" },
        { "array of structures, mode 1 texts", "null null null" },
        { "array of structures, mode 1 numbers", "1 0 9" },
        { "class field, mode 1 result", "00000000" },
        { "class field, mode 1 seen", "a" },
        { "class field, mode 1 text", "null 0 9" },
        { "[In, Out] class, mode 1 result", "00000000" },
        { "[In, Out] class, mode 1 texts", "null null null" },
        { "array of structures, mode 2 result", "00000000" },
        { "array of structures, mode 2 seen", "a" },
        { "array of structures, mode 2 texts", "a new c" },
        { "array of structures, mode 2 numbers", "1 1 9" },
        { "class field, mode 2 result", "00000000" },
        { "class field, mode 2 seen", "a" },
        { "class field, mode 2 text", "new 5 9" },
        { "name, then a price that does not fit: result", "8002000a" },
        { "name, then a price that does not fit: price", "0" },
        { "price that does not fit, then name: result", "8002000a" },
        { "price that does not fit, then name: name", "null" },
        { "price that does not fit, then name: price", "0" },
        { "old error kept by a call that sets none", "5" },
        { "old error seen inside the call", "5" },
        { "error stored by a call", "8 8" },
        { "object in a VARIANT, mode 0 result", "00000000" },
        { "object in a VARIANT, mode 0 type", "13" },
        { "object in a VARIANT, mode 0 old references", "0" },
        { "object in a VARIANT, mode 0 new references", "0" },
        { "interface field, mode 0 result", "00000000" },
        { "interface field, mode 0 seen", "1" },
        { "interface field, mode 0 pointer", "old" },
        { "interface field, mode 0 old references", "0" },
        { "interface field, mode 0 new references", "0" },
        { "object in a VARIANT, mode 1 result", "00000000" },
        { "object in a VARIANT, mode 1 type", "0" },
        { "object in a VARIANT, mode 1 old references", "-1" },
        { "object in a VARIANT, mode 1 new references", "0" },
        { "interface field, mode 1 result", "00000000" },
        { "interface field, mode 1 seen", "1" },
        { "interface field, mode 1 pointer", "null" },
        { "interface field, mode 1 old references", "-1" },
        { "interface field, mode 1 new references", "0" },
        { "object in a VARIANT, mode 2 result", "00000000" },
        { "object in a VARIANT, mode 2 type", "13" },
        { "object in a VARIANT, mode 2 old references", "-1" },
        { "object in a VARIANT, mode 2 new references", "1" },
        { "interface field, mode 2 result", "00000000" },
        { "interface field, mode 2 seen", "1" },
        { "interface field, mode 2 pointer", "new" },
        { "interface field, mode 2 old references", "-1" },
        { "interface field, mode 2 new references", "1" },
        { "out interface field result", "00000000" },
        { "out interface field pointer", "True" },
        { "out interface field references", "1" },
        { "StructureToPtr interface field references", "1" },
        { "DestroyStructure interface field references", "0" },
        { "DestroyStructure interface field pointer", "True" },
        { "interface field to native, action 0 during the call", "1" },
        { "interface field to native, action 0 value", "b" },
        { "interface field to native, action 0 a references", "0" },
        { "interface field to native, action 0 b references", "0" },
        { "interface field to native, action 1 during the call", "1" },
        { "interface field to native, action 1 value", "a" },
        { "interface field to native, action 1 a references", "0" },
        { "interface field to native, action 1 b references", "0" },
        { "interface field to native, action 2 during the call", "0" },
        { "interface field to native, action 2 value", "a" },
        { "interface field to native, action 2 a references", "0" },
        { "interface field to native, action 2 b references", "0" },
        { "empty fields by ref to native", "ok" },
        { "ref array of texts seen", "one two" },
        { "ref array of texts result", "1 one" },
        { "ref class, mode 0 result", "00000000" },
        { "ref class, mode 0 texts", "a c d" },
        { "ref class, mode 1 result", "00000000" },
        { "ref class, mode 1 texts", "null null null" },
        { "ref class, mode 2 result", "00000000" },
        { "ref class, mode 2 texts", "none" },
        { "out Currency without an address", "80004003" },
        { "ref Currency without an address", "80004003" },
    };

    static int checks, failures;
    static void Check(string name, object actual)
    {
        checks++;
        string expected;
        if (!Expected.TryGetValue(name, out expected)) { Console.WriteLine("MEASURED " + name + " = " + actual); return; }
        if (expected == "" + actual) return;
        failures++;
        Console.WriteLine("FAIL " + name + ": expected " + expected + ", got " + actual);
    }

    static IntPtr Filled(int size) { IntPtr p = Marshal.AllocCoTaskMem(size + 16); for (int i = 0; i < size + 16; i++) Marshal.WriteByte(p, i, 0xCC); return p; }
    static string Bytes(IntPtr p, int from, int count)
    {
        bool zero = true, old = true;
        for (int i = 0; i < count; i++) { byte b = Marshal.ReadByte(p, from + i); if (b != 0) zero = false; if (b != 0xCC) old = false; }
        return zero ? "zero" : old ? "untouched" : "written";
    }
    static string Text(IntPtr p) { return p == IntPtr.Zero ? "null" : Marshal.PtrToStringUni(p); }
    static int Offset<T>(string field) { return (int)Marshal.OffsetOf(typeof(T), field); }
    static int Count(IntPtr unknown) { Marshal.AddRef(unknown); return Marshal.Release(unknown); }

    static void Null<T>(string name, T value, string field, int size)
    {
        IntPtr p = Filled(Marshal.SizeOf(typeof(T)));
        string result;
        try { Marshal.StructureToPtr(value, p, false); result = Bytes(p, Offset<T>(field), size); } catch (Exception e) { result = e.GetType().Name; }
        Check(name, result);
        if (result == "zero") Marshal.DestroyStructure(p, typeof(T));
    }

    static int Call(int slot, IntPtr value)
    {
        IntPtr self = Marshal.GetComInterfaceForObject(work, typeof(IWork));
        var call = (Raw)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(self), (3 + slot) * IntPtr.Size), typeof(Raw));
        int result = call(self, value);
        Marshal.Release(self);
        return result;
    }
    static readonly Work work = new Work();

    static void Main()
    {
        int ptr = IntPtr.Size, item = Marshal.SizeOf(typeof(Item));

        Null("null array of structures", new WithItems(), "Items", 3 * item);
        Null("null class field", new WithInner(), "Value", item);
        Null("null array of numbers", new WithNumbers(), "Values", 12);
        Null("null array of texts", new WithTexts(), "Values", 3 * ptr);
        Null("null array of wide characters", new WithWideChars(), "Values", 8);
        Null("null array of narrow characters", new WithNarrowChars(), "Values", 4);
        Null("null fixed text", new WithFixedText(), "Value", 2);
        Null("short array of structures", new WithItems { Items = new Item[2] }, "Items", 3 * item);
        Null("short array of numbers", new WithNumbers { Values = new int[2] }, "Values", 12);
        Null("long array of numbers", new WithNumbers { Values = new int[5] }, "Values", 12);

        int first = Offset<WithItems>("Items"), inner = Offset<WithInner>("Value");
        {
            IntPtr p = Filled(Marshal.SizeOf(typeof(WithItems)));
            Marshal.StructureToPtr(new WithItems { Items = new[] { new Item { Text = "a" }, new Item { Text = "b" }, new Item { Text = "c" }, new Item { Text = "d" }, new Item { Text = "e" } }, After = 9 }, p, false);
            Check("long array of structures, last text", Text(Marshal.ReadIntPtr(p, first + 2 * item)));
            Check("long array of structures, next field", Marshal.ReadInt32(p, Offset<WithItems>("After")));
            Check("long array of structures, memory behind", Bytes(p, Marshal.SizeOf(typeof(WithItems)), 16));

            foreach (int length in new[] { 3, 4, 6 })
            {
                char[] letters = "abcdef".Substring(0, length).ToCharArray();
                p = Filled(Marshal.SizeOf(typeof(WithWideChars)));
                string result;
                try { Marshal.StructureToPtr(new WithWideChars { Values = letters, After = 9 }, p, false); result = Marshal.PtrToStringUni((IntPtr)((long)p + Offset<WithWideChars>("Values")), 4) + " " + Marshal.ReadInt32(p, Offset<WithWideChars>("After")) + " " + new string(((WithWideChars)Marshal.PtrToStructure(p, typeof(WithWideChars))).Values); }
                catch (Exception e) { result = e.GetType().Name; }
                Check(length + " wide characters for 4", result);
                p = Filled(Marshal.SizeOf(typeof(WithNarrowChars)));
                try { Marshal.StructureToPtr(new WithNarrowChars { Values = letters, After = 9 }, p, false); result = Marshal.PtrToStringAnsi((IntPtr)((long)p + Offset<WithNarrowChars>("Values")), 4) + " " + Marshal.ReadInt32(p, Offset<WithNarrowChars>("After")) + " " + new string(((WithNarrowChars)Marshal.PtrToStructure(p, typeof(WithNarrowChars))).Values); }
                catch (Exception e) { result = e.GetType().Name; }
                Check(length + " narrow characters for 4", result);
            }
        }
        for (Work.Mode = 0; Work.Mode < 3; Work.Mode++)
        {
            IntPtr p = Filled(Marshal.SizeOf(typeof(WithItems)));
            Marshal.StructureToPtr(new WithItems { Before = 1, Items = new[] { new Item { Text = "a", Number = 1 }, new Item { Text = "b", Number = 2 }, new Item { Text = "c", Number = 3 } }, After = 9 }, p, false);
            string n = "array of structures, mode " + Work.Mode;
            Check(n + " result", Call(0, p).ToString("x8"));
            Check(n + " seen", Work.Seen);
            Check(n + " texts", Text(Marshal.ReadIntPtr(p, first)) + " " + Text(Marshal.ReadIntPtr(p, first + item)) + " " + Text(Marshal.ReadIntPtr(p, first + 2 * item)));
            Check(n + " numbers", Marshal.ReadInt32(p) + " " + Marshal.ReadInt32(p, first + ptr) + " " + Marshal.ReadInt32(p, Offset<WithItems>("After")));

            p = Filled(Marshal.SizeOf(typeof(WithInner)));
            Marshal.StructureToPtr(new WithInner { Before = 1, Value = new Inner { Text = "a", Number = 5 }, After = 9 }, p, false);
            n = "class field, mode " + Work.Mode;
            Check(n + " result", Call(1, p).ToString("x8"));
            Check(n + " seen", Work.Seen);
            Check(n + " text", Text(Marshal.ReadIntPtr(p, inner)) + " " + Marshal.ReadInt32(p, inner + ptr) + " " + Marshal.ReadInt32(p, Offset<WithInner>("After")));

            p = Filled(Marshal.SizeOf(typeof(ItemsClass)));
            Marshal.StructureToPtr(new ItemsClass { Before = 1, Items = new[] { new Item { Text = "a" }, new Item { Text = "b" }, new Item { Text = "c" } }, Value = new Inner { Text = "d" }, After = 9 }, p, false);
            int i1 = Offset<ItemsClass>("Items"), i2 = Offset<ItemsClass>("Value");
            if (Work.Mode < 2)
            {
                n = "[In, Out] class, mode " + Work.Mode;
                Check(n + " result", Call(10, p).ToString("x8"));
                Check(n + " texts", Text(Marshal.ReadIntPtr(p, i1)) + " " + Text(Marshal.ReadIntPtr(p, i1 + 2 * item)) + " " + Text(Marshal.ReadIntPtr(p, i2)));
            }
        }

        {
            IntPtr p = Filled(Marshal.SizeOf(typeof(NameThenPrice)));
            Marshal.StructureToPtr(new NameThenPrice { Name = "old", Price = 1 }, p, false);
            Check("name, then a price that does not fit: result", Call(2, p).ToString("x8"));
            Check("name, then a price that does not fit: price", Marshal.ReadInt64(p, Offset<NameThenPrice>("Price")));
            p = Filled(Marshal.SizeOf(typeof(PriceThenName)));
            Marshal.StructureToPtr(new PriceThenName { Name = "old", Price = 1 }, p, false);
            Check("price that does not fit, then name: result", Call(3, p).ToString("x8"));
            Check("price that does not fit, then name: name", Text(Marshal.ReadIntPtr(p, Offset<PriceThenName>("Name"))));
            Check("price that does not fit, then name: price", Marshal.ReadInt64(p, Offset<PriceThenName>("Price")));
        }

        for (int i = 0; i < 3; i++)
        {
            GetTickCount(); StoreLastError(7); SetLastError(5); GetTickCount();
            int kept = Marshal.GetLastWin32Error();
            SetLastError(5); int read = ReadLastError();
            StoreLastError(8); int stored = Marshal.GetLastWin32Error(); int again = Marshal.GetLastWin32Error();
            if (i == 2) { Check("old error kept by a call that sets none", kept); Check("old error seen inside the call", read); Check("error stored by a call", stored + " " + again); }
        }

        var a = new Thing { Number = 1 }; var b = new Thing { Number = 2 };
        IntPtr ua = Marshal.GetComInterfaceForObject(a, typeof(IThing)), ub = Marshal.GetComInterfaceForObject(b, typeof(IThing));
        Work.Next = b; Work.NextObject = b;
        for (Work.Mode = 0; Work.Mode < 3; Work.Mode++)
        {
            IntPtr v = Marshal.AllocCoTaskMem(24);
            for (int i = 0; i < 24; i++) Marshal.WriteByte(v, i, 0);
            Marshal.WriteInt16(v, 13); Marshal.WriteIntPtr(v, 8, ua); Marshal.AddRef(ua);
            int a0 = Count(ua), b0 = Count(ub);
            string n = "object in a VARIANT, mode " + Work.Mode;
            Check(n + " result", Call(4, v).ToString("x8"));
            Check(n + " type", Marshal.ReadInt16(v));
            Check(n + " old references", Count(ua) - a0);
            Check(n + " new references", Count(ub) - b0);

            IntPtr h = Marshal.AllocCoTaskMem(Marshal.SizeOf(typeof(Holder)));
            int field = Offset<Holder>("Value");
            Marshal.WriteInt32(h, 1); Marshal.WriteIntPtr(h, field, ua); Marshal.AddRef(ua);
            a0 = Count(ua); b0 = Count(ub);
            n = "interface field, mode " + Work.Mode;
            Check(n + " result", Call(7, h).ToString("x8"));
            Check(n + " seen", Work.Seen);
            IntPtr now = Marshal.ReadIntPtr(h, field);
            Check(n + " pointer", now == ua ? "old" : now == ub ? "new" : now == IntPtr.Zero ? "null" : "other");
            Check(n + " old references", Count(ua) - a0);
            Check(n + " new references", Count(ub) - b0);
        }
        {
            IntPtr h = Marshal.AllocCoTaskMem(Marshal.SizeOf(typeof(Holder)));
            int field = Offset<Holder>("Value"), b0 = Count(ub);
            Check("out interface field result", Call(8, h).ToString("x8"));
            Check("out interface field pointer", Marshal.ReadIntPtr(h, field) == ub);
            Check("out interface field references", Count(ub) - b0);

            b0 = Count(ub);
            Marshal.StructureToPtr(new Holder { Value = b }, h, false);
            Check("StructureToPtr interface field references", Count(ub) - b0);
            Marshal.DestroyStructure(h, typeof(Holder));
            Check("DestroyStructure interface field references", Count(ub) - b0);
            Check("DestroyStructure interface field pointer", Marshal.ReadIntPtr(h, field) == IntPtr.Zero);
        }

        int seen = 0, seenField = Offset<Holder>("Value"); int action = 0;
        NativePointer native = delegate(IntPtr p)
        {
            seen = Count(ub);
            if (action == 1) { Marshal.Release(Marshal.ReadIntPtr(p, seenField)); Marshal.WriteIntPtr(p, seenField, ua); Marshal.AddRef(ua); }
            if (action == 2) { Marshal.WriteIntPtr(p, seenField, ua); Marshal.AddRef(ua); }
        };
        IntPtr entry = Native(native);
        var holderRef = (PassHolderRef)Marshal.GetDelegateForFunctionPointer(entry, typeof(PassHolderRef));
        var holderOut = (PassHolderOut)Marshal.GetDelegateForFunctionPointer(entry, typeof(PassHolderOut));
        for (action = 0; action < 3; action++)
        {
            int a0 = Count(ua), b0 = Count(ub); var holder = new Holder { Value = b };
            string n = "interface field to native, action " + action;
            if (action < 2) holderRef(ref holder); else holderOut(out holder);
            Check(n + " during the call", seen - b0);
            Check(n + " value", holder.Value == a ? "a" : holder.Value == b ? "b" : "other");
            Check(n + " a references", Count(ua) - a0);
            Check(n + " b references", Count(ub) - b0);
        }

        NativePointer nothing = delegate(IntPtr p) { };
        entry = Native(nothing);
        var classRef = (PassClassRef)Marshal.GetDelegateForFunctionPointer(entry, typeof(PassClassRef));
        var itemsRef = (PassItemsRef)Marshal.GetDelegateForFunctionPointer(entry, typeof(PassItemsRef));
        string worst = "ok";
        for (int i = 0; i < 200; i++)
        {
            for (int j = 0; j < 8; j++) Marshal.FreeCoTaskMem(Filled(8 + 16 * j));
            var c = new ItemsClass { Before = 1, After = 9 };
            classRef(ref c);
            if (c == null || c.Items == null || c.Items.Length != 3 || c.Items[0].Text != null || c.Items[2].Number != 0 || c.Value == null || c.Value.Text != null || c.After != 9) worst = "class: " + (c == null ? "null" : c.Items == null ? "no items" : c.Value == null ? "no value" : "other");
            var s = new WithItems { Before = 1, After = 9 };
            itemsRef(ref s);
            if (s.Items == null || s.Items.Length != 3 || s.Items[0].Text != null || s.Items[2].Number != 0 || s.After != 9) worst = "structure";
        }
        Check("empty fields by ref to native", worst);

        string textsSeen = "";
        NativePointer readTexts = delegate(IntPtr p) { IntPtr list = Marshal.ReadIntPtr(p); textsSeen = Text(Marshal.ReadIntPtr(list)) + " " + Text(Marshal.ReadIntPtr(list, ptr)); };
        var texts = (PassTexts)Marshal.GetDelegateForFunctionPointer(Native(readTexts), typeof(PassTexts));
        var list1 = new[] { "one", "two" };
        string outcome;
        try { texts(ref list1); outcome = list1 == null ? "null" : list1.Length + " " + string.Join(",", list1); } catch (Exception e) { outcome = e.GetType().Name; }
        Check("ref array of texts seen", textsSeen);
        Check("ref array of texts result", outcome);

        for (Work.Mode = 0; Work.Mode < 3; Work.Mode++)
        {
            IntPtr p = Filled(Marshal.SizeOf(typeof(ItemsClass)));
            Marshal.StructureToPtr(new ItemsClass { Before = 1, Items = new[] { new Item { Text = "a" }, new Item { Text = "b" }, new Item { Text = "c" } }, Value = new Inner { Text = "d" }, After = 9 }, p, false);
            int i1 = Offset<ItemsClass>("Items"), i2 = Offset<ItemsClass>("Value");
            IntPtr pp = Marshal.AllocCoTaskMem(ptr);
            Marshal.WriteIntPtr(pp, p);
            string n = "ref class, mode " + Work.Mode;
            Check(n + " result", Call(11, pp).ToString("x8"));
            p = Marshal.ReadIntPtr(pp);
            Check(n + " texts", p == IntPtr.Zero ? "none" : Text(Marshal.ReadIntPtr(p, i1)) + " " + Text(Marshal.ReadIntPtr(p, i1 + 2 * item)) + " " + Text(Marshal.ReadIntPtr(p, i2)));
        }

        Check("out Currency without an address", Call(6, IntPtr.Zero).ToString("x8"));
        Check("ref Currency without an address", Call(5, IntPtr.Zero).ToString("x8"));

        GC.KeepAlive(native); GC.KeepAlive(nothing); GC.KeepAlive(readTexts);
        Console.WriteLine("structureowner {0}: {1} checks, {2} failures", IntPtr.Size * 8, checks, failures);
        Environment.Exit(failures);
    }
}
