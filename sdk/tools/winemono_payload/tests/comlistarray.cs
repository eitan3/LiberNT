/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test native lists of COM objects passed to and from .NET code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;

[ComVisible(true), Guid("7e3f0a51-6a0e-4c53-9a55-0d7a6f3c1c01"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IItem { int Id(); }

[ComVisible(true), ClassInterface(ClassInterfaceType.AutoDispatch)]
public class Item : IItem
{
    readonly int id;
    public Item(int id) { this.id = id; }
    public int Id() { return id; }
}

[ComImport, Guid("7e3f0a51-6a0e-4c53-9a55-0d7a6f3c1c02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IAddItems
{
    void AddItems(string directory, [MarshalAs(UnmanagedType.IDispatch)] object parent, int count,
        [In, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IDispatch, SizeParamIndex = 2)] object[] files,
        [In, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.LPWStr, SizeParamIndex = 2)] string[] paths,
        [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 2)] IntPtr[] cookies,
        [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 2)] uint[] ids);
}

[ComVisible(true), Guid("7e3f0a51-6a0e-4c53-9a55-0d7a6f3c1c03"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IReceive
{
    int Take(int count, [In, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IDispatch, SizeParamIndex = 0)] object[] items);
}

[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class Receive : IReceive
{
    public int Take(int count, object[] items) { return items.Length * 100 + ((IItem)items[count - 1]).Id(); }
}

static class Program
{
    delegate void Raw(IntPtr list, int count);

    delegate void ObjUnk([MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IUnknown, SizeParamIndex = 1)] object[] a, int n);
    delegate void ObjDisp([MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IDispatch, SizeParamIndex = 1)] object[] a, int n);
    delegate void ObjVar([MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] object[] a, int n);
    delegate void ObjVarStruct([MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.Struct, SizeParamIndex = 1)] object[] a, int n);
    delegate void Itf([MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] IItem[] a, int n);
    delegate void ItfSub([MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.Interface, SizeParamIndex = 1)] IItem[] a, int n);
    delegate void Stm([MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] IStream[] a, int n);

    delegate void OutObjUnk([Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IUnknown, SizeParamIndex = 1)] object[] a, int n);
    delegate void OutObjDisp([Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IDispatch, SizeParamIndex = 1)] object[] a, int n);
    delegate void OutObjVar([Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] object[] a, int n);
    delegate void OutItf([Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] IItem[] a, int n);
    delegate void IoObjUnk([In, Out, MarshalAs(UnmanagedType.LPArray, ArraySubType = UnmanagedType.IUnknown, SizeParamIndex = 1)] object[] a, int n);
    delegate void IoObjVar([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] object[] a, int n);
    delegate void IoItf([In, Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 1)] IItem[] a, int n);

    delegate int QueryRaw(IntPtr self, ref Guid iid, out IntPtr result);
    delegate int CountRaw(IntPtr self);
    delegate int AddRaw(IntPtr self, IntPtr directory, IntPtr parent, int count, IntPtr files, IntPtr paths, IntPtr cookies, IntPtr ids);
    delegate int TakeRaw(IntPtr self, int count, IntPtr items, out int result);
    delegate int IdRaw(IntPtr self, out int result);

    [DllImport("kernel32")]
    static extern IntPtr VirtualAlloc(IntPtr address, IntPtr size, int type, int protect);
    [DllImport("kernel32")]
    static extern int SetErrorMode(int mode);
    [DllImport("ole32")]
    static extern int CreateStreamOnHGlobal(IntPtr handle, bool delete, out IntPtr stream);

    static readonly Guid Unknown = new Guid("00000000-0000-0000-C000-000000000046");
    static readonly Guid Dispatch = new Guid("00020400-0000-0000-C000-000000000046");
    static readonly int P = IntPtr.Size, V = 8 + 2 * IntPtr.Size;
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
    static Raw ToManaged(Delegate body) { return (Raw)Marshal.GetDelegateForFunctionPointer(Thunk(body), typeof(Raw)); }
    static T Slot<T>(IntPtr p, int n) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), n * P), typeof(T)); }
    static IntPtr At(IntPtr list, int i) { return Marshal.ReadIntPtr(list, i * P); }
    static int NativeId(IntPtr p) { int id; return Slot<IdRaw>(p, 3)(p, out id) == 0 ? id : -1; }
    static int Refs(IntPtr p) { Marshal.AddRef(p); return Marshal.Release(p); }
    static IntPtr Stream() { IntPtr s; if (CreateStreamOnHGlobal(IntPtr.Zero, true, out s) != 0) throw new Exception("stream"); return s; }
    static bool Same(IntPtr p, object o) { IntPtr u = Marshal.GetIUnknownForObject(o); Marshal.Release(u); return p == u; }

    static bool Is(IntPtr p, Guid iid, object o)
    {
        IntPtr q, u;
        if (p == IntPtr.Zero || Marshal.QueryInterface(p, ref iid, out q) != 0) return false;
        Marshal.Release(q);
        Guid unknown = Unknown;
        if (Marshal.QueryInterface(p, ref unknown, out u) != 0) return false;
        Marshal.Release(u);
        return p == q && Same(u, o);
    }

    static IntPtr List(params IntPtr[] p)
    {
        IntPtr m = Marshal.AllocCoTaskMem(p.Length * P);
        Marshal.Copy(p, 0, m, p.Length);
        return m;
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
        Item one = new Item(1), two = new Item(2), three = new Item(3);

        Check("to native: object[] as IUnknown", () => { bool r = false;
            ToNative<ObjUnk>((l, n) => r = n == 3 && Is(At(l, 0), Unknown, one) && At(l, 1) == IntPtr.Zero && Is(At(l, 2), Unknown, three))(new object[] { one, null, three }, 3); return r; });
        Check("to native: object[] as IDispatch", () => { bool r = false;
            ToNative<ObjDisp>((l, n) => r = n == 3 && Is(At(l, 0), Dispatch, one) && At(l, 1) == IntPtr.Zero && Is(At(l, 2), Dispatch, three))(new object[] { one, null, three }, 3); return r; });
        Check("to native: interface[]", () => { bool r = false;
            ToNative<Itf>((l, n) => r = NativeId(At(l, 0)) == 1 && At(l, 1) == IntPtr.Zero && NativeId(At(l, 2)) == 3)(new IItem[] { one, null, three }, 3); return r; });
        Check("to native: interface[] as Interface", () => { bool r = false;
            ToNative<ItfSub>((l, n) => r = NativeId(At(l, 0)) == 1 && At(l, 1) == IntPtr.Zero && NativeId(At(l, 2)) == 3)(new IItem[] { one, null, three }, 3); return r; });
        Check("to native: null and empty array", () => { int r = 0;
            ObjUnk u = ToNative<ObjUnk>((l, n) => r += l == IntPtr.Zero ? 1 : 10); u(null, 0); u(new object[0], 0); return r == 11; });
        Check("to native: object[] as VARIANT", () => { bool r = false;
            Raw body = (l, n) => r = Marshal.ReadInt16(l) == 3 && Marshal.ReadInt32(l, 8) == 5 && Marshal.ReadInt16(l, V) == 8 && Marshal.PtrToStringBSTR(Marshal.ReadIntPtr(l, V + 8)) == "abc" && Marshal.ReadInt16(l, 2 * V) == 0;
            ToNative<ObjVar>(body)(new object[] { 5, "abc", null }, 3); if (!r) return false; r = false;
            ToNative<ObjVarStruct>(body)(new object[] { 5, "abc", null }, 3); return r; });
        Check("to native: wrapped native objects, references balanced", () => { bool r = false; IntPtr s = Stream(); object o = Marshal.GetObjectForIUnknown(s);
            ObjUnk u = ToNative<ObjUnk>((l, n) => r = At(l, 0) == s && At(l, 1) == s); u(new object[] { o, o }, 2); int before = Refs(s);
            u(new object[] { o, o }, 2); u(new object[] { o, o }, 2); return r && Refs(s) == before; });
        Check("to native: managed objects, references balanced", () => { IntPtr p = Marshal.GetIUnknownForObject(two); int before = Refs(p);
            ToNative<ObjUnk>((l, n) => { })(new object[] { two, two }, 2); ToNative<ObjDisp>((l, n) => { })(new object[] { two, two }, 2); ToNative<Itf>((l, n) => { })(new IItem[] { two, two }, 2);
            int after = Refs(p); Marshal.Release(p); return after == before; });
        Check("to native: object without IDispatch is refused", () => { bool called = false; object o = Marshal.GetObjectForIUnknown(Stream());
            try { ToNative<ObjDisp>((l, n) => called = true)(new object[] { one, o }, 2); } catch (InvalidCastException) { return !called; } return false; });
        Check("to native: [In] array is not copied back", () => { object[] a = { one };
            ToNative<ObjUnk>((l, n) => { IntPtr old = At(l, 0); Marshal.WriteIntPtr(l, Marshal.GetIUnknownForObject(two)); if (old != IntPtr.Zero) Marshal.Release(old); })(a, 1); return a[0] == one; });
        Check("to native: [Out] object[]", () => { object[] a = new object[2], b = new object[2]; bool zero = false;
            ToNative<OutObjUnk>((l, n) => { zero = At(l, 0) == IntPtr.Zero && At(l, 1) == IntPtr.Zero; Marshal.WriteIntPtr(l, Marshal.GetIUnknownForObject(two)); })(a, 2);
            ToNative<OutObjDisp>((l, n) => Marshal.WriteIntPtr(l, P, Marshal.GetIDispatchForObject(three)))(b, 2); return zero && a[0] == two && a[1] == null && b[0] == null && b[1] == three; });
        Check("to native: [Out] interface[], references balanced", () => { IItem[] a = new IItem[2]; IntPtr p = Marshal.GetIUnknownForObject(two); int before = Refs(p);
            ToNative<OutItf>((l, n) => Marshal.WriteIntPtr(l, P, Marshal.GetComInterfaceForObject(two, typeof(IItem))))(a, 2);
            int after = Refs(p); Marshal.Release(p); return a[0] == null && a[1] == two && after == before; });
        Check("to native: [Out] object[] as VARIANT", () => { object[] a = new object[3];
            ToNative<OutObjVar>((l, n) => { Marshal.GetNativeVariantForObject(7, l); Marshal.GetNativeVariantForObject("xy", (IntPtr)(l.ToInt64() + V)); })(a, 3); return (int)a[0] == 7 && (string)a[1] == "xy" && a[2] == null; });
        Check("to native: [In, Out] object[]", () => { object[] a = { one, two, null }; bool r = false;
            ToNative<IoObjUnk>((l, n) => { r = Is(At(l, 0), Unknown, one); Marshal.Release(At(l, 0)); Marshal.WriteIntPtr(l, IntPtr.Zero); Marshal.WriteIntPtr(l, 2 * P, Marshal.GetIUnknownForObject(three)); })(a, 3);
            return r && a[0] == null && a[1] == two && a[2] == three; });
        Check("to native: [In, Out] interface[]", () => { IItem[] a = { one, two }; bool r = false;
            ToNative<IoItf>((l, n) => { r = NativeId(At(l, 0)) == 1; Marshal.Release(At(l, 0)); Marshal.WriteIntPtr(l, Marshal.GetComInterfaceForObject(three, typeof(IItem))); })(a, 2); return r && a[0] == three && a[1] == two; });
        Check("to native: [In, Out] object[] as VARIANT", () => { object[] a = { 1, "q" }; bool r = false;
            ToNative<IoObjVar>((l, n) => { r = Marshal.ReadInt32(l, 8) == 1; Marshal.WriteInt32(l, 8, 9); })(a, 2); return r && (int)a[0] == 9 && (string)a[1] == "q"; });

        Check("to .NET: object[] from IUnknown and IDispatch", () => { object[] g = null, h = null; IntPtr s = Stream();
            ToManaged((ObjUnk)((a, n) => g = a))(List(Marshal.GetIUnknownForObject(one), IntPtr.Zero, s), 3); ToManaged((ObjDisp)((a, n) => h = a))(List(Marshal.GetIDispatchForObject(two), IntPtr.Zero), 2);
            return g.Length == 3 && g[0] == one && g[1] == null && g[2] is IStream && h.Length == 2 && h[0] == two && h[1] == null; });
        Check("to .NET: interface[]", () => { IItem[] g = null; IStream[] h = null;
            ToManaged((Itf)((a, n) => g = a))(List(Marshal.GetComInterfaceForObject(one, typeof(IItem)), IntPtr.Zero), 2); ToManaged((Stm)((a, n) => h = a))(List(Stream()), 1);
            return g.Length == 2 && g[0] == one && g[1] == null && h.Length == 1 && h[0] != null; });
        Check("to .NET: object[] from VARIANT", () => { object[] g = null; IntPtr m = Marshal.AllocCoTaskMem(2 * V); Marshal.GetNativeVariantForObject(5, m); Marshal.GetNativeVariantForObject("abc", (IntPtr)(m.ToInt64() + V));
            ToManaged((ObjVar)((a, n) => g = a))(m, 2); if (!((int)g[0] == 5 && (string)g[1] == "abc")) return false; g = null;
            ToManaged((ObjVarStruct)((a, n) => g = a))(m, 2); return (int)g[0] == 5 && (string)g[1] == "abc"; });
        Check("to .NET: null array", () => { bool r = false; ToManaged((ObjUnk)((a, n) => r = a == null))(IntPtr.Zero, 0); return r; });
        Check("to .NET: caller keeps its references", () => { IntPtr p = Marshal.GetIUnknownForObject(two); int before = Refs(p);
            ToManaged((ObjUnk)((a, n) => { }))(List(p, p), 2); int after = Refs(p); Marshal.Release(p); return after == before; });
        Check("to .NET: [Out] object[]", () => { IntPtr l = List((IntPtr)1, (IntPtr)1), k = List((IntPtr)1); bool clean = false;
            ToManaged((OutObjUnk)((a, n) => { clean = a.Length == 2 && a[0] == null && a[1] == null; a[0] = two; }))(l, 2); ToManaged((OutObjDisp)((a, n) => a[0] = three))(k, 1);
            return clean && Is(At(l, 0), Unknown, two) && At(l, 1) == IntPtr.Zero && Is(At(k, 0), Dispatch, three) && Marshal.Release(At(l, 0)) >= 0; });
        Check("to .NET: [Out] interface[]", () => { IntPtr l = List((IntPtr)1, (IntPtr)1); ToManaged((OutItf)((a, n) => a[1] = three))(l, 2); return At(l, 0) == IntPtr.Zero && NativeId(At(l, 1)) == 3; });
        Check("to .NET: [Out] object[] as VARIANT", () => { IntPtr m = Marshal.AllocCoTaskMem(2 * V); for (int i = 0; i < 2 * V; i++) Marshal.WriteByte(m, i, 0);
            ToManaged((OutObjVar)((a, n) => { a[0] = 8; a[1] = "z"; }))(m, 2); return Marshal.ReadInt16(m) == 3 && Marshal.ReadInt32(m, 8) == 8 && (string)Marshal.GetObjectForNativeVariant((IntPtr)(m.ToInt64() + V)) == "z"; });
        Check("to .NET: [In, Out] object[]", () => { IntPtr l = List(Marshal.GetIUnknownForObject(one), Marshal.GetIUnknownForObject(two)); bool r = false;
            ToManaged((IoObjUnk)((a, n) => { r = a[0] == one && a[1] == two; a[0] = three; }))(l, 2); return r && Is(At(l, 0), Unknown, three) && Is(At(l, 1), Unknown, two); });

        Check("COM call to native: the call Visual Studio makes", () => { bool r = false; IntPtr[] cookies = new IntPtr[2]; uint[] ids = new uint[2];
            IntPtr self = Marshal.AllocCoTaskMem(P), table = Marshal.AllocCoTaskMem(4 * P); Marshal.WriteIntPtr(self, table);
            Marshal.WriteIntPtr(table, 0, Thunk((QueryRaw)((IntPtr t, ref Guid iid, out IntPtr q) => { bool k = iid == Unknown || iid == typeof(IAddItems).GUID; q = k ? t : IntPtr.Zero; return k ? 0 : unchecked((int)0x80004002); })));
            Marshal.WriteIntPtr(table, P, Thunk((CountRaw)(t => 2))); Marshal.WriteIntPtr(table, 2 * P, Thunk((CountRaw)(t => 1)));
            Marshal.WriteIntPtr(table, 3 * P, Thunk((AddRaw)((t, dir, parent, n, files, paths, c, i) => {
                r = Marshal.PtrToStringBSTR(dir) == "dir" && Is(parent, Dispatch, one) && n == 2 && Is(At(files, 0), Dispatch, two) && Is(At(files, 1), Dispatch, three) && Marshal.PtrToStringUni(At(paths, 1)) == "b";
                Marshal.WriteIntPtr(c, P, (IntPtr)77); Marshal.WriteInt32(i, 4, 88); return 0; })));
            ((IAddItems)Marshal.GetObjectForIUnknown(self)).AddItems("dir", one, 2, new object[] { two, three }, new[] { "a", "b" }, cookies, ids);
            return r && cookies[1] == (IntPtr)77 && ids[1] == 88; });
        Check("COM call to .NET", () => { IntPtr p = Marshal.GetComInterfaceForObject(new Receive(), typeof(IReceive)); int v;
            return Slot<TakeRaw>(p, 3)(p, 2, List(Marshal.GetIDispatchForObject(one), Marshal.GetIDispatchForObject(two)), out v) == 0 && v == 202; });

        GC.Collect();
        GC.WaitForPendingFinalizers();
        GC.KeepAlive(keep);
        Console.WriteLine(failures + " failures");
        return failures;
    }
}
