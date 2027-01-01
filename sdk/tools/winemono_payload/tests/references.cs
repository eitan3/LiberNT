/*
 * PROJECT:     LiberNT Wine Mono payload tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test ref parameters with and without [In, Out] between native and managed code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;

[ComVisible(true), Guid("5d3f0a51-6a0e-4c53-9a55-0d7a6f3c1b01")]
public interface IItem
{
    int Number();
}

[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Item : IItem
{
    public readonly string Name;
    public Item(string name) { Name = name; }
    public int Number() { return Name.Length; }
}

[StructLayout(LayoutKind.Sequential)]
public struct Text
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Value;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public struct Number
{
    public int Value;
}

[StructLayout(LayoutKind.Sequential)]
public class TextClass
{
    [MarshalAs(UnmanagedType.LPWStr)] public string Value;
    public int Number;
}

[StructLayout(LayoutKind.Sequential)]
public class NumberClass
{
    public int Value;
}

public class PrefixMarshaler : ICustomMarshaler
{
    public static ICustomMarshaler GetInstance(string cookie) { return new PrefixMarshaler(); }
    public void CleanUpManagedData(object o) { }
    public void CleanUpNativeData(IntPtr p) { Marshal.FreeCoTaskMem(p); }
    public int GetNativeDataSize() { return -1; }
    public IntPtr MarshalManagedToNative(object o) { return o == null ? IntPtr.Zero : Marshal.StringToCoTaskMemUni("native " + o); }
    public object MarshalNativeToManaged(IntPtr p) { return p == IntPtr.Zero ? null : "managed " + Marshal.PtrToStringUni(p); }
}

public static class Program
{
    delegate void NPointer(IntPtr p);

    delegate void RString([MarshalAs(UnmanagedType.LPWStr)] ref string v);
    delegate void IString([In, Out, MarshalAs(UnmanagedType.LPWStr)] ref string v);
    delegate void OnlyIString([In, MarshalAs(UnmanagedType.LPWStr)] ref string v);
    delegate void RBasic([MarshalAs(UnmanagedType.BStr)] ref string v);
    delegate void IBasic([In, Out, MarshalAs(UnmanagedType.BStr)] ref string v);
    delegate void OnlyIBasic([In, MarshalAs(UnmanagedType.BStr)] ref string v);
    delegate void RText(ref Text v);
    delegate void IText([In, Out] ref Text v);
    delegate void OnlyIText([In] ref Text v);
    delegate void RNumber(ref Number v);
    delegate void INumber([In, Out] ref Number v);
    delegate void OnlyINumber([In] ref Number v);
    delegate void RClass(ref TextClass v);
    delegate void IClass([In, Out] ref TextClass v);
    delegate void OnlyIClass([In] ref TextClass v);
    delegate void RNumberClass(ref NumberClass v);
    delegate void INumberClass([In, Out] ref NumberClass v);
    delegate void OnlyINumberClass([In] ref NumberClass v);
    delegate void ONumberClass(out NumberClass v);
    delegate void OClass(out TextClass v);
    delegate void RInterface(ref IItem v);
    delegate void IInterface([In, Out] ref IItem v);
    delegate void OnlyIInterface([In] ref IItem v);
    delegate void RUnknown([MarshalAs(UnmanagedType.IUnknown)] ref object v);
    delegate void IUnknownRef([In, Out, MarshalAs(UnmanagedType.IUnknown)] ref object v);
    delegate void OnlyIUnknownRef([In, MarshalAs(UnmanagedType.IUnknown)] ref object v);
    delegate void RVariant([MarshalAs(UnmanagedType.Struct)] ref object v);
    delegate void IVariant([In, Out, MarshalAs(UnmanagedType.Struct)] ref object v);
    delegate void OnlyIVariant([In, MarshalAs(UnmanagedType.Struct)] ref object v);
    delegate void RArray([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] ref int[] v);
    delegate void IArray([In, Out, MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] ref int[] v);
    delegate void OnlyIArray([In, MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] ref int[] v);
    delegate void RBool(ref bool v);
    delegate void IBool([In, Out] ref bool v);
    delegate void OnlyIBool([In] ref bool v);
    delegate void RCustom([MarshalAs(UnmanagedType.CustomMarshaler, MarshalTypeRef = typeof(PrefixMarshaler))] ref string v);
    delegate void ICustom([In, Out, MarshalAs(UnmanagedType.CustomMarshaler, MarshalTypeRef = typeof(PrefixMarshaler))] ref string v);
    delegate void OnlyICustom([In, MarshalAs(UnmanagedType.CustomMarshaler, MarshalTypeRef = typeof(PrefixMarshaler))] ref string v);

    [DllImport("kernel32.dll")]
    static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protect);
    [DllImport("oleaut32.dll")]
    static extern IntPtr SafeArrayCreateVector(short type, int lower, int count);
    [DllImport("oleaut32.dll")]
    static extern int SafeArrayAccessData(IntPtr array, out IntPtr data);
    [DllImport("oleaut32.dll")]
    static extern int SafeArrayUnaccessData(IntPtr array);
    [DllImport("oleaut32.dll")]
    static extern int SafeArrayDestroy(IntPtr array);
    [DllImport("oleaut32.dll")]
    static extern int VariantClear(IntPtr variant);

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

    static IntPtr Zeroed(int size)
    {
        IntPtr p = Marshal.AllocCoTaskMem(size);
        for (int i = 0; i < size; i++)
            Marshal.WriteByte(p, i, 0);
        return p;
    }

    static readonly Item old = new Item("old"), other = new Item("new");

    static int Count(object o, int change)
    {
        IntPtr p = Marshal.GetIUnknownForObject(o);
        return Marshal.Release(p) - change;
    }

    /* native values: how to store and read each type */
    struct Kind
    {
        public Action<IntPtr, bool> Store;
        public Func<IntPtr, string> Read;
        public Kind(Action<IntPtr, bool> store, Func<IntPtr, string> read) { Store = store; Read = read; }
    }

    static string Wide(IntPtr p) { return p == IntPtr.Zero ? "null" : Marshal.PtrToStringUni(p); }
    static string Object(object o) { return o == null ? "null" : ((Item)o).Name; }

    static readonly Kind String = new Kind((p, second) => { Marshal.FreeCoTaskMem(Marshal.ReadIntPtr(p)); Marshal.WriteIntPtr(p, Marshal.StringToCoTaskMemUni(second ? "new" : "old")); }, p => Wide(Marshal.ReadIntPtr(p)));
    static readonly Kind Basic = new Kind((p, second) => { Marshal.FreeBSTR(Marshal.ReadIntPtr(p)); Marshal.WriteIntPtr(p, Marshal.StringToBSTR(second ? "new" : "old")); }, p => Wide(Marshal.ReadIntPtr(p)));
    static readonly Kind Plain = new Kind((p, second) => Marshal.WriteInt32(p, second ? 2 : 1), p => Marshal.ReadInt32(p).ToString());
    static readonly Kind Class = new Kind((p, second) =>
    {
        IntPtr s = Marshal.ReadIntPtr(p);
        if (s == IntPtr.Zero)
            Marshal.WriteIntPtr(p, s = Zeroed(2 * IntPtr.Size));
        String.Store(s, second);
    }, p => Marshal.ReadIntPtr(p) == IntPtr.Zero ? "null" : String.Read(Marshal.ReadIntPtr(p)));
    static readonly Kind PlainClass = new Kind((p, second) =>
    {
        IntPtr s = Marshal.ReadIntPtr(p);
        if (s == IntPtr.Zero)
            Marshal.WriteIntPtr(p, s = Zeroed(IntPtr.Size));
        Marshal.WriteInt32(s, second ? 2 : 1);
    }, p => Marshal.ReadIntPtr(p) == IntPtr.Zero ? "null" : Marshal.ReadInt32(Marshal.ReadIntPtr(p)).ToString());
    static readonly Kind Unknown = new Kind((p, second) =>
    {
        if (Marshal.ReadIntPtr(p) != IntPtr.Zero)
            Marshal.Release(Marshal.ReadIntPtr(p));
        Marshal.WriteIntPtr(p, Marshal.GetComInterfaceForObject(second ? other : old, typeof(IItem)));
    }, p => Marshal.ReadIntPtr(p) == IntPtr.Zero ? "null" : Object(Marshal.GetObjectForIUnknown(Marshal.ReadIntPtr(p))));
    static readonly Kind Variant = new Kind((p, second) => { VariantClear(p); Marshal.GetNativeVariantForObject(second ? "new" : "old", p); }, p => (Marshal.GetObjectForNativeVariant(p) ?? "null").ToString());
    static readonly Kind Array = new Kind((p, second) =>
    {
        IntPtr data, a = SafeArrayCreateVector(3, 0, 1);
        if (Marshal.ReadIntPtr(p) != IntPtr.Zero)
            SafeArrayDestroy(Marshal.ReadIntPtr(p));
        SafeArrayAccessData(a, out data);
        Marshal.WriteInt32(data, second ? 2 : 1);
        SafeArrayUnaccessData(a);
        Marshal.WriteIntPtr(p, a);
    }, p =>
    {
        IntPtr data, a = Marshal.ReadIntPtr(p);
        if (a == IntPtr.Zero)
            return "null";
        SafeArrayAccessData(a, out data);
        string s = Marshal.ReadInt32(data).ToString();
        SafeArrayUnaccessData(a);
        return s;
    });
    static readonly Kind Bool = new Kind((p, second) => Marshal.WriteInt32(p, second ? 0 : 1), p => Marshal.ReadInt32(p).ToString());

    /* managed caller: what native code saw, and what the caller has after native code stored a new value */
    static void Down<T>(string name, string expected, Kind kind, Func<T, string> call)
    {
        Check(name + ", to native", expected, Try(delegate
        {
            string saw = null;
            string result = call(As<T>(new NPointer(delegate(IntPtr p)
            {
                saw = kind.Read(p);
                /* native code does not own an [In] value, so it may only replace the pointer */
                if (name.StartsWith("in ref"))
                    Marshal.WriteIntPtr(p, IntPtr.Zero);
                kind.Store(p, true);
            })));
            return "saw " + saw + ", has " + result;
        }));
    }

    /* native caller: what managed code saw, and what the caller has after managed code stored a new value */
    static string seen;
    static void Up(string name, string expected, Kind kind, Delegate target)
    {
        Check(name + ", to managed", expected, Try(delegate
        {
            IntPtr p = Zeroed(64);
            kind.Store(p, false);
            int oldCount = Count(old, 0), otherCount = Count(other, 0);
            seen = null;
            As<NPointer>(target)(p);
            string counts = object.Equals(kind, Unknown) ? ", old " + Count(old, oldCount).ToString("+0;-0;0") + ", new " + Count(other, otherCount).ToString("+0;-0;0") : "";
            return "saw " + seen + ", has " + kind.Read(p) + counts;
        }));
    }

    static string See(TextClass v) { return v == null ? "null" : v.Value ?? "null"; }
    static string See(NumberClass v) { return v == null ? "null" : v.Value.ToString(); }
    static string Same(object a, object b) { return a == b ? ", same object" : ", other object"; }

    /* Each of these runs in a process of its own: native code replaces a class by another one or by null. */
    static readonly string[] Classes = { "ref class", "in out ref class", "out class", "ref number class", "out number class" };
    static readonly string[,] Expected =
    {
        { "saw object, has new", null, "saw null, has new", "saw null, has null" },
        { "saw object, has new", null, "saw null, has new", "saw null, has null" },
        { "saw null, has new", "saw null, has null", "saw null, has new", "saw null, has null" },
        { "saw object, has 2", null, "saw null, has 2", "saw null, has null" },
        { "saw null, has 2", "saw null, has null", "saw null, has 2", "saw null, has null" },
    };
    static readonly string[] Changes = { "set to other", "set to null", "null to other", "null to null" };

    static T Replace<T>(bool other, bool free, bool text)
    {
        return As<T>(new NPointer(delegate(IntPtr p)
        {
            IntPtr s = Marshal.ReadIntPtr(p);
            seen = s == IntPtr.Zero ? "saw null" : "saw object";
            if (free && s != IntPtr.Zero)
            {
                if (text)
                    Marshal.FreeCoTaskMem(Marshal.ReadIntPtr(s));
                Marshal.FreeCoTaskMem(s);
            }
            Marshal.WriteIntPtr(p, IntPtr.Zero);
            if (other && text)
                Class.Store(p, true);
            else if (other)
                PlainClass.Store(p, true);
        }));
    }

    static string ReplaceClass(int type, int change, bool free)
    {
        bool set = change < 2, other = change % 2 == 0;
        TextClass v = set ? new TextClass() : null;
        NumberClass n = set ? new NumberClass() : null;

        switch (type)
        {
        case 0: Replace<RClass>(other, free, true)(ref v); return seen + ", has " + See(v);
        case 1: Replace<IClass>(other, free, true)(ref v); return seen + ", has " + See(v);
        case 2: Replace<OClass>(other, free, true)(out v); return seen + ", has " + See(v);
        case 3: Replace<RNumberClass>(other, free, false)(ref n); return seen + ", has " + See(n);
        default: Replace<ONumberClass>(other, free, false)(out n); return seen + ", has " + See(n);
        }
    }

    static string Child(string arguments)
    {
        System.Diagnostics.ProcessStartInfo info = new System.Diagnostics.ProcessStartInfo(typeof(Program).Assembly.Location, arguments);
        info.UseShellExecute = false;
        info.RedirectStandardOutput = true;
        using (System.Diagnostics.Process process = System.Diagnostics.Process.Start(info))
        {
            string output = process.StandardOutput.ReadToEnd().Trim();
            process.WaitForExit();
            return process.ExitCode == 0 ? output : "exit " + process.ExitCode.ToString("x8");
        }
    }

    public static int Main(string[] arguments)
    {
        if (arguments.Length == 3)
        {
            Console.WriteLine(Try(() => ReplaceClass(int.Parse(arguments[0]), int.Parse(arguments[1]), arguments[2] == "free")));
            return 0;
        }

        Down<RString>("ref string", "saw old, has new", String, d => { string v = "old"; d(ref v); return v; });
        Down<IString>("in out ref string", "saw old, has new", String, d => { string v = "old"; d(ref v); return v; });
        Down<OnlyIString>("in ref string", "saw old, has old", String, d => { string v = "old"; d(ref v); return v; });
        Up("ref string", "saw old, has new", String, new RString((ref string v) => { seen = v ?? "null"; v = "new"; }));
        Up("in out ref string", "saw old, has new", String, new IString((ref string v) => { seen = v ?? "null"; v = "new"; }));
        Up("in ref string", "saw old, has old", String, new OnlyIString((ref string v) => { seen = v ?? "null"; v = "new"; }));

        Down<RBasic>("ref BSTR", "saw old, has new", Basic, d => { string v = "old"; d(ref v); return v; });
        Down<IBasic>("in out ref BSTR", "saw old, has new", Basic, d => { string v = "old"; d(ref v); return v; });
        Down<OnlyIBasic>("in ref BSTR", "saw old, has old", Basic, d => { string v = "old"; d(ref v); return v; });
        Up("ref BSTR", "saw old, has new", Basic, new RBasic((ref string v) => { seen = v ?? "null"; v = "new"; }));
        Up("in out ref BSTR", "saw old, has new", Basic, new IBasic((ref string v) => { seen = v ?? "null"; v = "new"; }));
        Up("in ref BSTR", "saw old, has old", Basic, new OnlyIBasic((ref string v) => { seen = v ?? "null"; v = "new"; }));

        Down<RText>("ref structure", "saw old, has new", String, d => { Text v = new Text(); v.Value = "old"; d(ref v); return v.Value; });
        Down<IText>("in out ref structure", "saw old, has new", String, d => { Text v = new Text(); v.Value = "old"; d(ref v); return v.Value; });
        Down<OnlyIText>("in ref structure", "saw old, has old", String, d => { Text v = new Text(); v.Value = "old"; d(ref v); return v.Value; });
        Up("ref structure", "saw old, has new", String, new RText((ref Text v) => { seen = v.Value ?? "null"; v.Value = "new"; }));
        Up("in out ref structure", "saw old, has new", String, new IText((ref Text v) => { seen = v.Value ?? "null"; v.Value = "new"; }));
        Up("in ref structure", "saw old, has old", String, new OnlyIText((ref Text v) => { seen = v.Value ?? "null"; v.Value = "new"; }));

        Down<RNumber>("ref plain structure", "saw 1, has 2", Plain, d => { Number v = new Number(); v.Value = 1; d(ref v); return v.Value.ToString(); });
        Down<INumber>("in out ref plain structure", "saw 1, has 2", Plain, d => { Number v = new Number(); v.Value = 1; d(ref v); return v.Value.ToString(); });
        Down<OnlyINumber>("in ref plain structure", "saw 1, has 2", Plain, d => { Number v = new Number(); v.Value = 1; d(ref v); return v.Value.ToString(); });
        Up("ref plain structure", "saw 1, has 2", Plain, new RNumber((ref Number v) => { seen = v.Value.ToString(); v.Value = 2; }));
        Up("in out ref plain structure", "saw 1, has 2", Plain, new INumber((ref Number v) => { seen = v.Value.ToString(); v.Value = 2; }));
        Up("in ref plain structure", "saw 1, has 2", Plain, new OnlyINumber((ref Number v) => { seen = v.Value.ToString(); v.Value = 2; }));

        Down<RClass>("ref class", "saw old, has new", Class, d => { TextClass v = new TextClass(); v.Value = "old"; d(ref v); return See(v); });
        Down<IClass>("in out ref class", "saw old, has new", Class, d => { TextClass v = new TextClass(); v.Value = "old"; d(ref v); return See(v); });
        Down<OnlyIClass>("in ref class", "saw old, has old", Class, d => { TextClass v = new TextClass(); v.Value = "old"; d(ref v); return See(v); });
        Up("ref class", "saw old, has new", Class, new RClass((ref TextClass v) => { seen = See(v); v = new TextClass(); v.Value = "new"; }));
        Up("in out ref class", "saw old, has new", Class, new IClass((ref TextClass v) => { seen = See(v); v = new TextClass(); v.Value = "new"; }));
        Up("in ref class", "saw old, has old", Class, new OnlyIClass((ref TextClass v) => { seen = See(v); v = new TextClass(); v.Value = "new"; }));

        Down<RNumberClass>("ref number class", "saw 1, has 2, other object", PlainClass, d => { NumberClass v = new NumberClass(), o = v; v.Value = 1; d(ref v); return See(v) + Same(v, o); });
        Down<INumberClass>("in out ref number class", "saw 1, has 2, other object", PlainClass, d => { NumberClass v = new NumberClass(), o = v; v.Value = 1; d(ref v); return See(v) + Same(v, o); });
        Down<OnlyINumberClass>("in ref number class", "saw 1, has 1, same object", PlainClass, d => { NumberClass v = new NumberClass(), o = v; v.Value = 1; d(ref v); return See(v) + Same(v, o); });
        Up("ref number class", "saw 1, has 2", PlainClass, new RNumberClass((ref NumberClass v) => { seen = See(v); v = new NumberClass(); v.Value = 2; }));
        Up("in out ref number class", "saw 1, has 2", PlainClass, new INumberClass((ref NumberClass v) => { seen = See(v); v = new NumberClass(); v.Value = 2; }));
        Up("in ref number class", "saw 1, has 1", PlainClass, new OnlyINumberClass((ref NumberClass v) => { seen = See(v); v = new NumberClass(); v.Value = 2; }));

        Down<RInterface>("ref interface", "saw old, has new", Unknown, d => { IItem v = old; d(ref v); return Object(v); });
        Down<IInterface>("in out ref interface", "saw old, has new", Unknown, d => { IItem v = old; d(ref v); return Object(v); });
        Down<OnlyIInterface>("in ref interface", "saw old, has old", Unknown, d => { IItem v = old; d(ref v); return Object(v); });
        Up("ref interface", "saw old, has new, old -1, new +1", Unknown, new RInterface((ref IItem v) => { seen = Object(v); v = other; }));
        Up("in out ref interface", "saw old, has new, old -1, new +1", Unknown, new IInterface((ref IItem v) => { seen = Object(v); v = other; }));
        Up("in ref interface", "saw old, has old, old 0, new 0", Unknown, new OnlyIInterface((ref IItem v) => { seen = Object(v); v = other; }));

        Down<RUnknown>("ref IUnknown object", "saw old, has new", Unknown, d => { object v = old; d(ref v); return Object(v); });
        Down<IUnknownRef>("in out ref IUnknown object", "saw old, has new", Unknown, d => { object v = old; d(ref v); return Object(v); });
        Down<OnlyIUnknownRef>("in ref IUnknown object", "saw old, has old", Unknown, d => { object v = old; d(ref v); return Object(v); });
        Up("ref IUnknown object", "saw old, has new, old -1, new +1", Unknown, new RUnknown((ref object v) => { seen = Object(v); v = other; }));
        Up("in out ref IUnknown object", "saw old, has new, old -1, new +1", Unknown, new IUnknownRef((ref object v) => { seen = Object(v); v = other; }));
        Up("in ref IUnknown object", "saw old, has old, old 0, new 0", Unknown, new OnlyIUnknownRef((ref object v) => { seen = Object(v); v = other; }));

        Down<RVariant>("ref VARIANT", "saw old, has new", Variant, d => { object v = "old"; d(ref v); return (v ?? "null").ToString(); });
        Down<IVariant>("in out ref VARIANT", "saw old, has new", Variant, d => { object v = "old"; d(ref v); return (v ?? "null").ToString(); });
        Down<OnlyIVariant>("in ref VARIANT", "saw old, has old", Variant, d => { object v = "old"; d(ref v); return (v ?? "null").ToString(); });
        Up("ref VARIANT", "saw old, has new", Variant, new RVariant((ref object v) => { seen = (v ?? "null").ToString(); v = "new"; }));
        Up("in out ref VARIANT", "saw old, has new", Variant, new IVariant((ref object v) => { seen = (v ?? "null").ToString(); v = "new"; }));
        Up("in ref VARIANT", "saw old, has old", Variant, new OnlyIVariant((ref object v) => { seen = (v ?? "null").ToString(); v = "new"; }));

        Down<RArray>("ref SAFEARRAY", "saw 1, has 2", Array, d => { int[] v = { 1 }; d(ref v); return v == null ? "null" : v[0].ToString(); });
        Down<IArray>("in out ref SAFEARRAY", "saw 1, has 2", Array, d => { int[] v = { 1 }; d(ref v); return v == null ? "null" : v[0].ToString(); });
        Down<OnlyIArray>("in ref SAFEARRAY", "saw 1, has 1", Array, d => { int[] v = { 1 }; d(ref v); return v == null ? "null" : v[0].ToString(); });
        Up("ref SAFEARRAY", "saw 1, has 2", Array, new RArray((ref int[] v) => { seen = v == null ? "null" : v[0].ToString(); v = new int[] { 2 }; }));
        Up("in out ref SAFEARRAY", "saw 1, has 2", Array, new IArray((ref int[] v) => { seen = v == null ? "null" : v[0].ToString(); v = new int[] { 2 }; }));
        Up("in ref SAFEARRAY", "saw 1, has 1", Array, new OnlyIArray((ref int[] v) => { seen = v == null ? "null" : v[0].ToString(); v = new int[] { 2 }; }));

        Down<RBool>("ref bool", "saw 1, has False", Bool, d => { bool v = true; d(ref v); return v.ToString(); });
        Down<IBool>("in out ref bool", "saw 1, has False", Bool, d => { bool v = true; d(ref v); return v.ToString(); });
        Down<OnlyIBool>("in ref bool", "saw 1, has True", Bool, d => { bool v = true; d(ref v); return v.ToString(); });
        Up("ref bool", "saw True, has 0", Bool, new RBool((ref bool v) => { seen = v.ToString(); v = false; }));
        Up("in out ref bool", "saw True, has 0", Bool, new IBool((ref bool v) => { seen = v.ToString(); v = false; }));
        Up("in ref bool", "saw True, has 1", Bool, new OnlyIBool((ref bool v) => { seen = v.ToString(); v = false; }));

        Down<RCustom>("ref custom", "saw native old, has managed new", String, d => { string v = "old"; d(ref v); return v; });
        Down<ICustom>("in out ref custom", "saw native old, has managed new", String, d => { string v = "old"; d(ref v); return v; });
        Down<OnlyICustom>("in ref custom", "saw native old, has old", String, d => { string v = "old"; d(ref v); return v; });
        Up("ref custom", "saw managed old, has native new", String, new RCustom((ref string v) => { seen = v ?? "null"; v = "new"; }));
        Up("in out ref custom", "saw managed old, has native new", String, new ICustom((ref string v) => { seen = v ?? "null"; v = "new"; }));
        Up("in ref custom", "saw managed old, has old", String, new OnlyICustom((ref string v) => { seen = v ?? "null"; v = "new"; }));

        for (int type = 0; type < Classes.Length; type++)
            /* "set to null" is left out for ref: there Windows 11 itself fails */
            for (int change = 0; change < Changes.Length; change++)
            {
                if (Expected[type, change] == null)
                    continue;
                foreach (string old in change < 2 && !Classes[type].StartsWith("out") ? new string[] { "free", "keep" } : new string[] { "free" })
                    Check(Classes[type] + ", " + Changes[change] + ", old one " + old, Expected[type, change], Child(type + " " + change + " " + old));
            }

        Console.WriteLine("references {0}: {1} checks, {2} failures", IntPtr.Size * 8, checks, failures);
        return failures;
    }
}
