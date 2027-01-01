/*
 * PROJECT:     LiberNT Wine Mono payload tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test delegate signatures, replaced native strings and Currency values in calls from native code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Diagnostics;
using System.Runtime.InteropServices;

[StructLayout(LayoutKind.Sequential)]
public struct OneText
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Value;
}

[StructLayout(LayoutKind.Sequential)]
public struct Text
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Value;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public struct NestedText
{
    public int Before;
    public Text Inner;
}

[StructLayout(LayoutKind.Sequential)]
public struct BasicText
{
    [MarshalAs(UnmanagedType.BStr)] public string Value;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public class TextClass
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Value;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public class BaseClass
{
    public int Number;
    [MarshalAs(UnmanagedType.LPWStr)] public string Value;
}

[StructLayout(LayoutKind.Sequential)]
public class DerivedClass : BaseClass
{
    public int More;
}

[StructLayout(LayoutKind.Sequential)]
public struct Money
{
    public int Before;
    [MarshalAs(UnmanagedType.Currency)] public decimal Value;
    public int After;
}

[StructLayout(LayoutKind.Sequential)]
public struct PlainDecimal
{
    public int Before;
    public decimal Value;
    public int After;
}

public static class Program
{
    delegate void NPointer(IntPtr p);
    delegate void NPointers(IntPtr a, IntPtr b, IntPtr c, IntPtr d);
    delegate IntPtr NResult();
    delegate void NLong(long value);
    delegate long NLongResult();

    delegate void MStruct(ref Text s);
    delegate void MStructIn([In] ref Text s);
    delegate void MStructOut([Out] out Text s);
    delegate void MStructRefOut([In, Out] ref Text s);
    delegate void MNested(ref NestedText s);
    delegate void MBasic(ref BasicText s);
    delegate void MClass([In, Out] TextClass s);
    delegate void MClassRef(ref TextClass s);
    delegate void MClasses([In, Out] TextClass a, [In, Out] TextClass b, [In, Out] TextClass c, [In, Out] TextClass d);
    delegate void MStructs([In, Out, MarshalAs(UnmanagedType.LPArray, SizeConst = 2)] Text[] s);
    delegate void MStrings([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr, SizeConst = 2)] string[] s);
    delegate void MString([MarshalAs(UnmanagedType.LPWStr)] ref string s);
    delegate void MStringIn([In, MarshalAs(UnmanagedType.LPWStr)] ref string s);
    delegate void MBasicString([MarshalAs(UnmanagedType.BStr)] ref string s);
    delegate void MWide([MarshalAs(UnmanagedType.LPWStr)] string s);
    delegate void MNarrow([MarshalAs(UnmanagedType.LPStr)] string s);
    delegate BaseClass MBaseResult();
    delegate void MIntOut([Out] int value);
    delegate void MOneOut([Out] OneText v);
    delegate void MStringOut([Out, MarshalAs(UnmanagedType.LPWStr)] string value);
    delegate void MMoney([MarshalAs(UnmanagedType.Currency)] decimal value);
    delegate void MMoneyRef([MarshalAs(UnmanagedType.Currency)] ref decimal value);
    [return: MarshalAs(UnmanagedType.Currency)] delegate decimal MMoneyResult();
    delegate void MMoneyStruct(ref Money value);

    const int Large = 1024 * 1024;

    static int checks, failures;
    static object keep;
    static string seen;

    static void Check(string name, string expected, string actual)
    {
        checks++;
        if (expected == actual)
            return;
        failures++;
        Console.WriteLine("FAIL {0}: expected {1}, got {2}", name, expected, actual);
    }

    [StructLayout(LayoutKind.Sequential)]
    struct MemoryInformation
    {
        public IntPtr BaseAddress, AllocationBase;
        public IntPtr AllocationProtect;
        public IntPtr RegionSize;
        public int State, Protect, Type, Pad;
    }

    [DllImport("kernel32.dll")]
    static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protect);

    [DllImport("kernel32.dll")]
    static extern IntPtr VirtualQuery(IntPtr address, out MemoryInformation information, IntPtr size);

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

    static string Try(Func<string> action)
    {
        try
        {
            return action();
        }
        catch (Exception exception)
        {
            return exception.GetType().Name;
        }
    }

    /* A block of this size has its own memory region, so the region is free as soon as the block is. */
    static IntPtr LargeText(bool basic)
    {
        string text = new string('o', Large);
        return basic ? Marshal.StringToBSTR(text) : Marshal.StringToCoTaskMemUni(text);
    }

    static string Released(IntPtr p)
    {
        MemoryInformation information;
        VirtualQuery(p, out information, new IntPtr(Marshal.SizeOf(typeof(MemoryInformation))));
        return information.State == 0x10000 ? "released" : "kept";
    }

    static IntPtr Zeroed(int size)
    {
        IntPtr p = Marshal.AllocCoTaskMem(size);
        for (int i = 0; i < size; i++)
            Marshal.WriteByte(p, i, 0);
        return p;
    }

    static string Old(int offset, bool basic, Delegate target)
    {
        return Try(delegate
        {
            IntPtr p = Zeroed(64), old = LargeText(basic);
            Marshal.WriteIntPtr(p, offset, old);
            seen = null;
            As<NPointer>(target)(p);
            IntPtr now = Marshal.ReadIntPtr(p, offset);
            return (seen == null ? "" : "saw " + seen.Length + ", ") + Released(old) + ", " +
                (now == old ? "same pointer" : now == IntPtr.Zero ? "null" : basic ? Marshal.PtrToStringBSTR(now) : Marshal.PtrToStringUni(now));
        });
    }

    static void OldStrings()
    {
        IntPtr large = LargeText(false);
        string before = Released(large);
        Marshal.FreeCoTaskMem(large);
        Check("control", "kept, released", before + ", " + Released(large));
        large = LargeText(true);
        before = Released(large);
        Marshal.FreeBSTR(large);
        Check("control, BSTR", "kept, released", before + ", " + Released(large));

        Check("ref string, replaced", "released, new", Old(0, false, new MString(delegate(ref string s) { s = "new"; })));
        Check("ref string, set to null", "released, null", Old(0, false, new MString(delegate(ref string s) { s = null; })));
        Check("ref string, unchanged", "saw 1048576, equal text", Old(0, false, new MString(delegate(ref string s) { seen = s; })).Replace("released, ", "").Replace("kept, ", "").Replace("same pointer", "equal text").Replace(new string('o', Large), "equal text"));
        Check("in ref string, replaced", "kept, same pointer", Old(0, false, new MStringIn(delegate(ref string s) { s = "new"; })));
        Check("ref BSTR, replaced", "released, new", Old(0, true, new MBasicString(delegate(ref string s) { s = "new"; })));
        Check("ref structure, replaced", "released, new", Old(0, false, new MStruct(delegate(ref Text s) { s.Value = "new"; })));
        Check("ref structure, set to null", "released, null", Old(0, false, new MStruct(delegate(ref Text s) { s.Value = null; })));
        Check("ref structure, unchanged", "equal text", Old(0, false, new MStruct(delegate(ref Text s) { s.Number = 1; })).Replace("released, ", "").Replace("kept, ", "").Replace("same pointer", "equal text").Replace(new string('o', Large), "equal text"));
        Check("in ref structure, replaced", "kept, same pointer", Old(0, false, new MStructIn(delegate(ref Text s) { s.Value = "new"; })));
        Check("in out ref structure, replaced", "released, new", Old(0, false, new MStructRefOut(delegate(ref Text s) { s.Value = "new"; })));
        Check("out structure", "kept, new", Old(0, false, new MStructOut(delegate(out Text s) { s = new Text(); s.Value = "new"; })));
        Check("ref structure with a BSTR, replaced", "released, new", Old(0, true, new MBasic(delegate(ref BasicText s) { s.Value = "new"; })));
        Check("ref nested structure, replaced", "released, new", Old(IntPtr.Size, false, new MNested(delegate(ref NestedText s) { s.Inner.Value = "new"; })));
        Check("in out class, replaced", "released, new", Old(0, false, new MClass(delegate(TextClass s) { s.Value = "new"; })));
        Check("in out structure array, replaced", "released, new", Old(0, false, new MStructs(delegate(Text[] s) { s[0].Value = "new"; })));
        Check("in out string array, replaced", "released, new", Old(0, false, new MStrings(delegate(string[] s) { s[0] = "new"; })));
        Check("ref class, replaced", "text released, class released, other pointer, new", Try(delegate
        {
            IntPtr p = Zeroed(IntPtr.Size), block = Zeroed(Large * 2), old = LargeText(false);
            Marshal.WriteIntPtr(p, block);
            Marshal.WriteIntPtr(block, old);
            As<NPointer>(new MClassRef(delegate(ref TextClass s) { s = new TextClass(); s.Value = "new"; }))(p);
            IntPtr now = Marshal.ReadIntPtr(p);
            return "text " + Released(old) + ", class " + Released(block) + ", " + (now == block ? "same pointer, " : "other pointer, ") + Marshal.PtrToStringUni(Marshal.ReadIntPtr(now));
        }));
        Check("ref class, set to null", "text released, class released, null", Try(delegate
        {
            IntPtr p = Zeroed(IntPtr.Size), block = Zeroed(Large * 2), old = LargeText(false);
            Marshal.WriteIntPtr(p, block);
            Marshal.WriteIntPtr(block, old);
            As<NPointer>(new MClassRef(delegate(ref TextClass s) { s = null; }))(p);
            return "text " + Released(old) + ", class " + Released(block) + ", " + (Marshal.ReadIntPtr(p) == IntPtr.Zero ? "null" : "not null");
        }));
    }

    static void TargetIn([In] ref Text s) { seen = s.Value; s.Value = "new"; }
    static void TargetPlain(ref Text s) { seen = s.Value; s.Value = "new"; }
    static void TargetString(string s) { seen = s; }
    static void TargetObject(object s) { seen = s == null ? "null" : s.GetType().Name + " " + s; }
    static DerivedClass TargetDerived() { DerivedClass d = new DerivedClass(); d.Number = 7; d.Value = "text"; d.More = 8; return d; }

    static string Direction(Delegate target)
    {
        return Try(delegate
        {
            IntPtr p = Zeroed(64);
            Marshal.WriteIntPtr(p, Marshal.StringToCoTaskMemUni("old"));
            seen = null;
            As<NPointer>(target)(p);
            return "saw " + (seen ?? "null") + ", holds " + Marshal.PtrToStringUni(Marshal.ReadIntPtr(p));
        });
    }

    static void Signatures()
    {
        Check("[In] on the delegate only", "saw old, holds old", Direction(new MStructIn(TargetPlain)));
        Check("[In] on the method only", "saw old, holds new", Direction(new MStruct(TargetIn)));
        Check("[In, Out] on the delegate only", "saw old, holds new", Direction(new MStructRefOut(TargetPlain)));
        Check("[In, Out] on the delegate, [In] on the method", "saw old, holds new", Direction(new MStructRefOut(TargetIn)));
        Check("one method, wide then narrow text", "text, text", Try(delegate
        {
            string result = "";
            As<NPointer>(new MWide(TargetString))(Marshal.StringToCoTaskMemUni("text"));
            result += seen;
            As<NPointer>(new MNarrow(TargetString))(Marshal.StringToCoTaskMemAnsi("text"));
            return result + ", " + seen;
        }));
        Check("method that takes a base type", "String text", Try(delegate { seen = null; As<NPointer>(new MWide(TargetObject))(Marshal.StringToCoTaskMemUni("text")); return seen; }));
        Check("method that returns a derived type", "7, text", Try(delegate
        {
            IntPtr p = As<NResult>(new MBaseResult(TargetDerived))();
            return Marshal.ReadInt32(p) + ", " + Marshal.PtrToStringUni(Marshal.ReadIntPtr(p, IntPtr.Size));
        }));
    }

    static void Classes()
    {
        Check("four [In, Out] classes", "1 2 3 4", Try(delegate
        {
            IntPtr a = Zeroed(64), b = Zeroed(64), c = Zeroed(64), d = Zeroed(64);
            As<NPointers>(new MClasses(delegate(TextClass w, TextClass x, TextClass y, TextClass z) { w.Number = 1; x.Number = 2; y.Number = 3; z.Number = 4; }))(a, b, c, d);
            return Marshal.ReadInt32(a, IntPtr.Size) + " " + Marshal.ReadInt32(b, IntPtr.Size) + " " + Marshal.ReadInt32(c, IntPtr.Size) + " " + Marshal.ReadInt32(d, IntPtr.Size);
        }));
    }

    static void OutNumber()
    {
        Check("[Out] on a number", "5", Try(delegate { seen = null; As<NPointer>(new MIntOut(delegate(int v) { seen = v.ToString(); }))(new IntPtr(5)); return seen; }));
    }

    static void OutString()
    {
        Check("[Out] on a string", "text", Try(delegate { seen = null; As<NPointer>(new MStringOut(delegate(string v) { seen = v; }))(Marshal.StringToCoTaskMemUni("text")); return seen ?? "null"; }));
    }

    static void OutStructure()
    {
        Check("[Out] on a structure", "text", Try(delegate { seen = null; As<NPointer>(new MOneOut(delegate(OneText v) { seen = v.Value; }))(Marshal.StringToCoTaskMemUni("text")); return seen ?? "null"; }));
    }

    static void MoneySize()
    {
        Check("size of a structure with Currency", "24, 8, 16", Try(delegate { return Marshal.SizeOf(typeof(Money)) + ", " + Marshal.OffsetOf(typeof(Money), "Value") + ", " + Marshal.OffsetOf(typeof(Money), "After"); }));
        Check("size of a structure with decimal", "32, 8, 24", Try(delegate { return Marshal.SizeOf(typeof(PlainDecimal)) + ", " + Marshal.OffsetOf(typeof(PlainDecimal), "Value") + ", " + Marshal.OffsetOf(typeof(PlainDecimal), "After"); }));
    }

    static void MoneyPointer()
    {
        IntPtr p = Zeroed(64);
        Money m = new Money();
        m.Before = 1;
        m.Value = 1.2345m;
        m.After = 2;
        Check("structure with Currency to memory", "1, 12345, 2", Try(delegate { Marshal.StructureToPtr(m, p, false); return Marshal.ReadInt32(p) + ", " + Marshal.ReadInt64(p, 8) + ", " + Marshal.ReadInt32(p, 16); }));
        Marshal.WriteInt64(p, 8, -20000);
        Check("structure with Currency from memory", "1, -2, 2", Try(delegate { m = (Money)Marshal.PtrToStructure(p, typeof(Money)); return m.Before + ", " + m.Value.ToString(System.Globalization.CultureInfo.InvariantCulture) + ", " + m.After; }));
        m.Value = decimal.MaxValue;
        Check("Currency out of range", "COMException", Try(delegate { Marshal.StructureToPtr(m, p, false); return "no exception"; }));
    }

    static void MoneyArguments()
    {
        Check("Currency to native code", "15000", Try(delegate { seen = null; As<MMoney>(new NLong(delegate(long v) { seen = v.ToString(); }))(1.5m); return seen; }));
        Check("Currency from native code", "1.5", Try(delegate { seen = null; As<NLong>(new MMoney(delegate(decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); }))(15000); return seen; }));
        Check("Currency zero from native code", "0.0000", Try(delegate { seen = null; As<NLong>(new MMoney(delegate(decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); }))(0); return seen; }));
        Check("Currency one hundred from native code", "100", Try(delegate { seen = null; As<NLong>(new MMoney(delegate(decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); }))(1000000); return seen; }));
        Check("Currency with four digits from native code", "1.2345", Try(delegate { seen = null; As<NLong>(new MMoney(delegate(decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); }))(12345); return seen; }));
        Check("Currency smallest from native code", "-922337203685477.5808", Try(delegate { seen = null; As<NLong>(new MMoney(delegate(decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); }))(long.MinValue); return seen; }));
        Check("Currency largest from native code", "922337203685477.5807", Try(delegate { seen = null; As<NLong>(new MMoney(delegate(decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); }))(long.MaxValue); return seen; }));
    }

    static void MoneyReferences()
    {
        Check("ref Currency to native code", "15000, 2.5", Try(delegate { decimal d = 1.5m; As<MMoneyRef>(new NPointer(delegate(IntPtr p) { seen = Marshal.ReadInt64(p).ToString(); Marshal.WriteInt64(p, 25000); }))(ref d); return seen + ", " + d.ToString(System.Globalization.CultureInfo.InvariantCulture); }));
        Check("ref Currency from native code", "1.5, 25000", Try(delegate { IntPtr p = Zeroed(16); Marshal.WriteInt64(p, 15000); As<NPointer>(new MMoneyRef(delegate(ref decimal v) { seen = v.ToString(System.Globalization.CultureInfo.InvariantCulture); v = 2.5m; }))(p); return seen + ", " + Marshal.ReadInt64(p); }));
        Check("ref structure with Currency from native code", "1.5, 25000", Try(delegate { IntPtr p = Zeroed(32); Marshal.WriteInt64(p, 8, 15000); As<NPointer>(new MMoneyStruct(delegate(ref Money v) { seen = v.Value.ToString(System.Globalization.CultureInfo.InvariantCulture); v.Value = 2.5m; }))(p); return seen + ", " + Marshal.ReadInt64(p, 8); }));
    }

    static void MoneyResults()
    {
        Check("Currency result from native code", "MarshalDirectiveException", Try(delegate { return As<MMoneyResult>(new NLongResult(delegate { return 15000; }))().ToString(System.Globalization.CultureInfo.InvariantCulture); }));
        Check("Currency result to native code", "MarshalDirectiveException", Try(delegate { return As<NLongResult>(new MMoneyResult(delegate { return 1.5m; }))().ToString(); }));
    }

    public static int Main(string[] arguments)
    {
        Action[] groups = { Signatures, OldStrings, Classes, OutNumber, OutString, OutStructure, MoneySize, MoneyPointer, MoneyArguments, MoneyReferences, MoneyResults };
        int total = 0;

        if (arguments.Length == 1)
        {
            groups[int.Parse(arguments[0])]();
            return failures;
        }
        for (int i = 0; i < groups.Length; i++)
        {
            ProcessStartInfo start = new ProcessStartInfo(typeof(Program).Assembly.Location, i.ToString());
            start.UseShellExecute = false;
            using (Process process = Process.Start(start))
            {
                process.WaitForExit();
                if (process.ExitCode < 0 || process.ExitCode > 100)
                {
                    Console.WriteLine("FAIL group {0} ended with {1:x8}", groups[i].Method.Name, process.ExitCode);
                    total++;
                }
                else
                    total += process.ExitCode;
            }
        }
        Console.WriteLine("callbackmarshal {0}: {1} failures", IntPtr.Size * 8, total);
        return total;
    }
}
