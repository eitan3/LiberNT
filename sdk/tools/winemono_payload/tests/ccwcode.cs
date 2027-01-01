/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test for the code that native callers of managed objects run: shared by the objects of a class, correct for each of them
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Runtime.InteropServices; using System.Threading;

[ComVisible(true), Guid("5a0d3c11-7c1e-4a53-9f0b-3c6f2f5d1a01"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IValue { int Get(); int Add(int n); [PreserveSig] int Kept(int n); void Text([MarshalAs(UnmanagedType.BStr)] string s, out int length); }
[ComVisible(true), Guid("5a0d3c11-7c1e-4a53-9f0b-3c6f2f5d1a02"), InterfaceType(ComInterfaceType.InterfaceIsDual)]
public interface IDual { int Number { get; set; } int Twice(int n); }
[ComVisible(true), Guid("5a0d3c11-7c1e-4a53-9f0b-3c6f2f5d1a03"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IOtherText { void Text([MarshalAs(UnmanagedType.LPWStr)] string s, out int length); }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)]
public class First : IValue, IDual, IOtherText {
    protected int v; public First(int n) { v = n; }
    public int Get() { return v; } public virtual int Add(int n) { return v + n; } public int Kept(int n) { return v * n; }
    public void Text(string s, out int length) { length = s.Length + v; } public int Number { get { return v; } set { v = value; } } public int Twice(int n) { return 2 * n + v; }
}
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Derived : First { public Derived(int n) : base(n) { } public override int Add(int n) { return v - n; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Second : IValue {
    public int Get() { return 1000; } public int Add(int n) { return 1000 + n; } public int Kept(int n) { return 1000 * n; } public void Text(string s, out int length) { length = 1000; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Where : IValue {
    public int Get() { return AppDomain.CurrentDomain.Id; } public int Add(int n) { return Program.Counter += n; } public int Kept(int n) { return n; } public void Text(string s, out int length) { length = 0; } }
public class Remote : MarshalByRefObject {
    public long Make() { return Marshal.GetComInterfaceForObject(new Where(), typeof(IValue)).ToInt64(); } public int Id() { return AppDomain.CurrentDomain.Id; } public int Counter() { return Program.Counter; }
    public int Use() { IntPtr p = new IntPtr(Make()); int r = Program.Get(p); Marshal.Release(p); return r; } }

class Program {
    public static int Counter; static int failures, checks;
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int GetF(IntPtr o, out int r);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int AddF(IntPtr o, int n, out int r);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int KeptF(IntPtr o, int n);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int TextF(IntPtr o, IntPtr s, out int r);
    static void Check(string what, object got, object want) { checks++; if (!Equals(got, want)) { failures++; Console.WriteLine("FAIL {0}: got {1}, expected {2}", what, got, want); } }
    static IntPtr Slot(IntPtr p, int n) { return Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), n * IntPtr.Size); }
    static T Fn<T>(IntPtr p, int n) where T : class { return Marshal.GetDelegateForFunctionPointer(Slot(p, n), typeof(T)) as T; }
    public static int Get(IntPtr p) { int r; int hr = Fn<GetF>(p, 3)(p, out r); return hr == 0 ? r : hr; }
    static int Add(IntPtr p, int n, int slot) { int r; int hr = Fn<AddF>(p, slot)(p, n, out r); return hr == 0 ? r : hr; }
    static int Text(IntPtr p, int slot, IntPtr s) { int r; int hr = Fn<TextF>(p, slot)(p, s, out r); return hr == 0 ? r : hr; }
    static int Same(IntPtr a, IntPtr b, int first, int count) { int n = 0; for (int i = first; i < first + count; i++) if (Slot(a, i) == Slot(b, i)) n++; return n; }

    [StructLayout(LayoutKind.Sequential)] struct Counters { public int cb, faults; public IntPtr a, b, c, d, e, f, commit, peak; }
    [DllImport("psapi.dll")] static extern bool GetProcessMemoryInfo(IntPtr process, ref Counters c, int size);
    static long Memory() { Counters c = new Counters(); c.cb = Marshal.SizeOf(c); GetProcessMemoryInfo(new IntPtr(-1), ref c, c.cb); return c.commit.ToInt64(); }
    static int Many(int count) {
        IValue[] o = new IValue[count]; IntPtr[] p = new IntPtr[count]; long before = Memory(); var w = System.Diagnostics.Stopwatch.StartNew();
        for (int i = 0; i < count; i++) { o[i] = new First(i); p[i] = Marshal.GetComInterfaceForObject(o[i], typeof(IValue)); }
        Console.WriteLine("info: {0} objects, {1} ms, {2} KB", count, w.ElapsedMilliseconds, (Memory() - before) >> 10);
        for (int i = 0; i < count; i++) if (Get(p[i]) != i) { Console.WriteLine("FAIL object {0}", i); return 1; }
        return 0;
    }

    static int Main(string[] args) {
        if (args.Length == 2 && args[0] == "many") return Many(int.Parse(args[1]));
        object[] keep = { new First(5), new First(70), new Derived(5), new Second() }; IntPtr[] p = new IntPtr[4], d = new IntPtr[3], t = new IntPtr[3];
        for (int i = 0; i < 4; i++) p[i] = Marshal.GetComInterfaceForObject(keep[i], typeof(IValue));
        for (int i = 0; i < 3; i++) { d[i] = Marshal.GetComInterfaceForObject(keep[i], typeof(IDual)); t[i] = Marshal.GetComInterfaceForObject(keep[i], typeof(IOtherText)); }

        Check("code shared by two objects of a class", Same(p[0], p[1], 3, 4), 4);
        Check("code shared by two objects of a class, dual interface", Same(d[0], d[1], 7, 3), 3);
        Console.WriteLine("info: derived class {0} of 4, other class {1} of 4, dual interface of derived class {2} of 3", Same(p[0], p[2], 3, 4), Same(p[0], p[3], 3, 4), Same(d[0], d[2], 7, 3));

        IntPtr bstr = Marshal.StringToBSTR("ab\0cd"); int[] get = { 5, 70, 5, 1000 }, add = { 8, 73, 2, 1003 }, kept = { 15, 210, 15, 3000 }, text = { 10, 75, 10, 1000 };
        for (int round = 0; round < 2; round++) for (int i = 0; i < 4; i++) {
            Check("Get of object " + i, Get(p[i]), get[i]); Check("Add of object " + i, Add(p[i], 3, 4), add[i]);
            Check("Kept of object " + i, Fn<KeptF>(p[i], 5)(p[i], 3), kept[i]); Check("counted text of object " + i, Text(p[i], 6, bstr), text[i]);
            if (i < 3) Check("terminated text of object " + i, Text(t[i], 3, bstr), get[i] + 2);
        }
        for (int i = 0; i < 3; i++) {
            int r; Check("setting the number of object " + i, Fn<KeptF>(d[i], 8)(d[i], 31 + i), 0); Fn<GetF>(d[i], 7)(d[i], out r);
            Check("number read back from object " + i, r, 31 + i); Check("Twice of object " + i, Add(d[i], 4, 9), 39 + i);
        }
        Marshal.FreeBSTR(bstr);

        AppDomain other = AppDomain.CreateDomain("other"); Remote remote = (Remote)other.CreateInstanceAndUnwrap(typeof(Remote).Assembly.FullName, "Remote");
        IntPtr here = Marshal.GetComInterfaceForObject(new Where(), typeof(IValue)), there = new IntPtr(remote.Make());
        for (int round = 0; round < 2; round++) {
            Check("domain of the object made here", Get(here), AppDomain.CurrentDomain.Id); Check("domain of the object made in the other domain", Get(there), remote.Id());
            Add(here, 1, 4); Add(there, 10, 4);
        }
        Check("counter here", Counter, 2); Check("counter in the other domain", remote.Counter(), 20);
        for (int i = 0; i < 3; i++) {
            AppDomain gone = AppDomain.CreateDomain("unloaded"); Remote far = (Remote)gone.CreateInstanceAndUnwrap(typeof(Remote).Assembly.FullName, "Remote");
            Check("domain that is unloaded afterwards", far.Use(), far.Id()); AppDomain.Unload(gone); Check("object made here after the unload", Get(here), AppDomain.CurrentDomain.Id);
        }

        const int threads = 8; var start = new Barrier(threads); int wrong = 0; var pool = new Thread[threads]; var slots = new IntPtr[threads];
        for (int i = 0; i < threads; i++) { int k = i; pool[i] = new Thread(() => {
            object o = k % 2 == 0 ? (object)new Racing(k) : new Racing(100 + k); start.SignalAndWait();
            IntPtr q = Marshal.GetComInterfaceForObject(o, typeof(IRacing)); slots[k] = Slot(q, 3); if (Get(q) != (k % 2 == 0 ? k : 100 + k)) Interlocked.Increment(ref wrong); GC.KeepAlive(o); }); pool[i].Start(); }
        foreach (var q in pool) q.Join();
        Check("wrong answers when eight threads start together", wrong, 0); int distinct = 0; for (int i = 1; i < threads; i++) if (slots[i] != slots[0]) distinct++;
        Check("threads that got other code", distinct, 0);
        GC.KeepAlive(keep); Console.WriteLine("{0} checks, {1} failures", checks, failures); return failures;
    }
}
[ComVisible(true), Guid("5a0d3c11-7c1e-4a53-9f0b-3c6f2f5d1a04"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IRacing { int Get(); }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Racing : IRacing { int v; public Racing(int n) { v = n; } public int Get() { return v; } }
