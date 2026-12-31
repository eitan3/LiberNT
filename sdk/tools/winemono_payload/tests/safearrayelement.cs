/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the declared element type of SAFEARRAY parameters
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Runtime.InteropServices; using System.Runtime.InteropServices.ComTypes;
[ComVisible(true), Guid("6d3f0a51-6a0e-4c53-9a55-0d7a6f3c1b01"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface ITask { int Id(); }
[ComVisible(true), Guid("6d3f0a51-6a0e-4c53-9a55-0d7a6f3c1b03"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IWithAVeryLongNameAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLetters { int Q(); }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Long1 : IWithAVeryLongNameAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLetters { public int Q() { return 6; } }
[ComVisible(true), Guid("6d3f0a51-6a0e-4c53-9a55-0d7a6f3c1b02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IEngine {
  int Wait(uint ms, [MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN, SafeArrayUserDefinedSubType = typeof(ITask))] Array tasks);
  int Sum([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] int[] v);
  int Ids([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN, SafeArrayUserDefinedSubType = typeof(ITask))] ITask[] v);
  int Sized(int n, [MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 0)] int[] v); }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Task1 : ITask { int n; public Task1(int n) { this.n = n; } public int Id() { return n; } }
[ComVisible(true), ClassInterface(ClassInterfaceType.None)] public class Engine : IEngine { public static Type Got; public int Sum(int[] v) { int s = 0; foreach (int i in v) s += i; return s; } public int Ids(ITask[] v) { return v[0].Id(); } public int Sized(int n, int[] v) { return v.Length * 100 + v[n - 1]; } public int Wait(uint ms, Array tasks) { Got = tasks.GetType(); int s = 0; foreach (ITask t in (ITask[])tasks) s = s * 10 + t.Id(); return s; } }
class P {
  delegate int WaitRaw(IntPtr self, uint ms, IntPtr sa, out int ret);
  delegate int ArrRaw(IntPtr self, IntPtr sa, out int ret); delegate int SizedRaw(IntPtr self, int n, int[] v, out int ret);
  static T Slot<T>(IntPtr p, int n) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), n * IntPtr.Size), typeof(T)); }
  delegate void InTask([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN, SafeArrayUserDefinedSubType = typeof(ITask))] Array a);
  delegate void InLong([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN, SafeArrayUserDefinedSubType = typeof(IWithAVeryLongNameAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLetters))] Array a);
  delegate void InStream([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN, SafeArrayUserDefinedSubType = typeof(IStream))] Array a);
  delegate void InPlain([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN)] Array a);
  delegate void InInt([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_I4)] Array a);
  delegate void InRaw(IntPtr a);
  delegate void OutTask([MarshalAs(UnmanagedType.SafeArray, SafeArraySubType = VarEnum.VT_UNKNOWN, SafeArrayUserDefinedSubType = typeof(ITask))] out Array a);
  delegate void OutRaw(out IntPtr a);
  [DllImport("oleaut32")] static extern IntPtr SafeArrayCreateVector(ushort vt, int lb, uint n);
  [DllImport("oleaut32")] static extern int SafeArrayPutElement(IntPtr sa, ref int i, IntPtr p);
  [DllImport("oleaut32")] static extern int SafeArrayPutElement(IntPtr sa, ref int i, ref int v);
  [DllImport("ole32")] static extern int CreateStreamOnHGlobal(IntPtr h, bool del, out IntPtr s);
  static IntPtr Make(params IntPtr[] p) { IntPtr sa = SafeArrayCreateVector(13, 0, (uint)p.Length); for (int i = 0; i < p.Length; i++) { int k = i; if (SafeArrayPutElement(sa, ref k, p[i]) != 0) throw new Exception("put"); } return sa; }
  static IntPtr T(int n) { return Marshal.GetIUnknownForObject(new Task1(n)); }
  [DllImport("kernel32")] static extern IntPtr VirtualAlloc(IntPtr a, IntPtr n, int t, int p);
  static IntPtr Thunk(Delegate d) { IntPtr f = Marshal.GetFunctionPointerForDelegate(d), m = VirtualAlloc(IntPtr.Zero, (IntPtr)32, 0x3000, 0x40); byte[] b;
    if (IntPtr.Size == 8) { b = new byte[14]; b[0] = 0xff; b[1] = 0x25; BitConverter.GetBytes(f.ToInt64()).CopyTo(b, 6); } else { b = new byte[6]; b[0] = 0x68; BitConverter.GetBytes(f.ToInt32()).CopyTo(b, 1); b[5] = 0xc3; }
    Marshal.Copy(b, 0, m, b.Length); return m; }
  static Array got; static int bad;
  static void Call(Delegate d, IntPtr sa) { got = null; var raw = (InRaw)Marshal.GetDelegateForFunctionPointer(Thunk(d), typeof(InRaw)); raw(sa); GC.KeepAlive(d); }
  static void C(string n, Func<bool> f) { string r; try { r = f() ? "ok  " : "FAIL"; } catch (Exception e) { r = "FAIL"; n += " [" + e.GetType().Name + "]"; } if (r == "FAIL") bad++; Console.WriteLine(r + " " + n + (r == "FAIL" && got != null ? " got " + got.GetType() : "")); }
  static int Main() {
    C("COM call: array has the declared type", () => { var e = new Engine(); IntPtr p = Marshal.GetComInterfaceForObject(e, typeof(IEngine)); IntPtr f = Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), 3 * IntPtr.Size); int r;
      int hr = ((WaitRaw)Marshal.GetDelegateForFunctionPointer(f, typeof(WaitRaw)))(p, 5, Make(T(1), T(2)), out r); if (hr != 0) Console.WriteLine("  hr {0:x} array {1}", hr, Engine.Got); return hr == 0 && r == 12 && Engine.Got == typeof(ITask[]); });
    C("COM call: typed arrays and size index", () => { IntPtr p = Marshal.GetComInterfaceForObject(new Engine(), typeof(IEngine)); int r1, r2, r3; IntPtr sa = SafeArrayCreateVector(3, 0, 2); int k = 1, v = 7; SafeArrayPutElement(sa, ref k, ref v);
      int h1 = Slot<ArrRaw>(p, 4)(p, sa, out r1), h2 = Slot<ArrRaw>(p, 5)(p, Make(T(9)), out r2), h3 = Slot<SizedRaw>(p, 6)(p, 3, new int[] { 1, 2, 5 }, out r3); return h1 == 0 && h2 == 0 && h3 == 0 && r1 == 7 && r2 == 9 && r3 == 305; });
    C("managed objects", () => { Call((InTask)(a => got = a), Make(T(3), T(4))); return got.GetType() == typeof(ITask[]) && ((ITask[])got)[1].Id() == 4; });
    C("native objects", () => { IntPtr s; CreateStreamOnHGlobal(IntPtr.Zero, true, out s); Call((InStream)(a => got = a), Make(s, s)); if (got.GetType() != typeof(IStream[])) return false; IStream q = ((IStream[])got)[1]; q.Write(new byte[] { 1, 2, 3 }, 3, IntPtr.Zero); System.Runtime.InteropServices.ComTypes.STATSTG st; q.Stat(out st, 1); return st.cbSize == 3; });
    C("long type name", () => { Call((InLong)(a => got = a), Make(Marshal.GetIUnknownForObject(new Long1()))); return got.GetType() == typeof(IWithAVeryLongNameAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLetters[]) && ((IWithAVeryLongNameAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLettersAndSomeMoreLetters[])got)[0].Q() == 6; });
    C("null element", () => { Call((InTask)(a => got = a), Make(T(3), IntPtr.Zero)); return got.GetType() == typeof(ITask[]) && got.GetValue(1) == null; });
    C("empty array", () => { Call((InTask)(a => got = a), Make()); return got.GetType() == typeof(ITask[]) && got.Length == 0; });
    C("null array", () => { got = new int[1]; bool n = false; Call((InTask)(a => n = a == null), IntPtr.Zero); return n; });
    C("no declared type stays object[]", () => { Call((InPlain)(a => got = a), Make(T(3))); return got.GetType() == typeof(object[]); });
    C("numbers stay int[]", () => { IntPtr sa = SafeArrayCreateVector(3, 0, 2); int k = 1, v = 7; SafeArrayPutElement(sa, ref k, ref v); Call((InInt)(a => got = a), sa); return got.GetType() == typeof(int[]) && (int)got.GetValue(1) == 7; });
    C("out array", () => { OutRaw w = (out IntPtr a) => { a = Make(T(8)); }; got = null; ((OutTask)Marshal.GetDelegateForFunctionPointer(Thunk(w), typeof(OutTask)))(out got); GC.KeepAlive(w); return got.GetType() == typeof(ITask[]) && ((ITask[])got)[0].Id() == 8; });
    Console.WriteLine(bad + " failures"); return bad; } }
